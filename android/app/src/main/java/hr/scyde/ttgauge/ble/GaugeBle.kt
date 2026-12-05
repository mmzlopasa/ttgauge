package hr.scyde.ttgauge.ble

import android.annotation.SuppressLint
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCallback
import android.bluetooth.BluetoothGattCharacteristic
import android.bluetooth.BluetoothGattDescriptor
import android.bluetooth.BluetoothManager
import android.bluetooth.BluetoothProfile
import android.bluetooth.le.ScanCallback
import android.bluetooth.le.ScanFilter
import android.bluetooth.le.ScanResult
import android.bluetooth.le.ScanSettings
import android.content.Context
import android.os.ParcelUuid
import android.util.Log
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withTimeout
import java.util.UUID

enum class ConnState { IDLE, SCANNING, CONNECTING, READY, ERROR }

/**
 * Bluetooth LE veza sa zaslonom "TT Gauge".
 * Android dopusta samo jednu GATT operaciju odjednom, pa sve ide kroz mutex.
 */
@SuppressLint("MissingPermission")
@Suppress("DEPRECATION")
class GaugeBle(private val context: Context) {

    companion object {
        private const val TAG = "GaugeBle"
        private fun uuid(short: Int): UUID =
            UUID.fromString(String.format("7a1f%04x-5c3e-4b8a-9d2f-1e6b3c8a9000", short))

        val SERVICE: UUID = uuid(0x0001)
        val LIVE: UUID = uuid(0x0002)
        val CONFIG: UUID = uuid(0x0003)
        val CMD: UUID = uuid(0x0004)
        val INFO: UUID = uuid(0x0005)
        val SCREEN: UUID = uuid(0x0006)
        val XFER: UUID = uuid(0x0007)
        val STATS: UUID = uuid(0x0008)
        val DTC: UUID = uuid(0x0009)
        val CCCD: UUID = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb")
    }

    private val manager = context.getSystemService(Context.BLUETOOTH_SERVICE) as BluetoothManager
    private val adapter get() = manager.adapter

    private val _state = MutableStateFlow(ConnState.IDLE)
    val state: StateFlow<ConnState> = _state

    private val _live = MutableStateFlow<ByteArray?>(null)
    val live: StateFlow<ByteArray?> = _live

    private var gatt: BluetoothGatt? = null
    private val opMutex = Mutex()
    private var pendingRead: CompletableDeferred<ByteArray>? = null
    private var pendingWrite: CompletableDeferred<Boolean>? = null
    private var pendingDesc: CompletableDeferred<Boolean>? = null
    private var setupDone: CompletableDeferred<Boolean>? = null
    private var scanning = false

    val isBluetoothOn: Boolean get() = adapter?.isEnabled == true

    /** Dogovorena velicina paketa (ATT MTU). */
    @Volatile var mtu: Int = 23
        private set

    /** Brza veza (kratki interval) za prijenos datoteka. */
    fun fastLink(on: Boolean) {
        gatt?.requestConnectionPriority(
            if (on) BluetoothGatt.CONNECTION_PRIORITY_HIGH else BluetoothGatt.CONNECTION_PRIORITY_BALANCED,
        )
    }

    /** Trazi zaslon i spaja se. Vraca true kad je veza spremna. */
    suspend fun connect(): Boolean {
        disconnect()
        val ad = adapter ?: return false.also { _state.value = ConnState.ERROR }
        val scanner = ad.bluetoothLeScanner ?: return false.also { _state.value = ConnState.ERROR }
        _state.value = ConnState.SCANNING

        val found = CompletableDeferred<BluetoothDevice>()
        val cb = object : ScanCallback() {
            override fun onScanResult(callbackType: Int, result: ScanResult) {
                found.complete(result.device)
            }

            override fun onScanFailed(errorCode: Int) {
                Log.w(TAG, "scan failed $errorCode")
                found.completeExceptionally(IllegalStateException("scan $errorCode"))
            }
        }
        val filter = ScanFilter.Builder().setServiceUuid(ParcelUuid(SERVICE)).build()
        val settings = ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build()
        scanner.startScan(listOf(filter), settings, cb)
        scanning = true
        val device = try {
            withTimeout(15_000) { found.await() }
        } catch (e: Exception) {
            null
        } finally {
            runCatching { scanner.stopScan(cb) }
            scanning = false
        }
        if (device == null) {
            _state.value = ConnState.ERROR
            return false
        }

        _state.value = ConnState.CONNECTING
        val ready = CompletableDeferred<Boolean>()
        setupDone = ready
        gatt = device.connectGatt(context, false, callback, BluetoothDevice.TRANSPORT_LE)
        val ok = try {
            withTimeout(20_000) { ready.await() }
        } catch (e: Exception) {
            false
        }
        if (!ok) {
            disconnect()
            _state.value = ConnState.ERROR
            return false
        }
        // Ukljuci obavijesti za LIVE
        val g = gatt ?: return false
        val ch = g.getService(SERVICE)?.getCharacteristic(LIVE)
        if (ch != null) {
            opMutex.withLock {
                g.setCharacteristicNotification(ch, true)
                val d = ch.getDescriptor(CCCD)
                if (d != null) {
                    val def = CompletableDeferred<Boolean>()
                    pendingDesc = def
                                d.value = BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE
                                g.writeDescriptor(d)
                    runCatching { withTimeout(5_000) { def.await() } }
                }
            }
        }
        _state.value = ConnState.READY
        return true
    }

    fun disconnect() {
        gatt?.let {
            runCatching { it.disconnect() }
            runCatching { it.close() }
        }
        gatt = null
        mtu = 23
        if (_state.value != ConnState.SCANNING) _state.value = ConnState.IDLE
    }

    suspend fun read(uuid: UUID): ByteArray? = opMutex.withLock {
        val g = gatt ?: return@withLock null
        val ch = g.getService(SERVICE)?.getCharacteristic(uuid) ?: return@withLock null
        val def = CompletableDeferred<ByteArray>()
        pendingRead = def
        if (!g.readCharacteristic(ch)) return@withLock null
        runCatching { withTimeout(5_000) { def.await() } }.getOrNull()
    }

    suspend fun write(uuid: UUID, data: ByteArray): Boolean = opMutex.withLock {
        val g = gatt ?: return@withLock false
        val ch = g.getService(SERVICE)?.getCharacteristic(uuid) ?: return@withLock false
        val def = CompletableDeferred<Boolean>()
        pendingWrite = def
        ch.writeType = BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT
        ch.value = data
        if (!g.writeCharacteristic(ch)) return@withLock false
        runCatching { withTimeout(5_000) { def.await() } }.getOrDefault(false)
    }

    /** Pisanje bez potvrde (brzo); ceka da Android preuzme paket. */
    suspend fun writeNoRsp(uuid: UUID, data: ByteArray): Boolean = opMutex.withLock {
        val g = gatt ?: return@withLock false
        val ch = g.getService(SERVICE)?.getCharacteristic(uuid) ?: return@withLock false
        val def = CompletableDeferred<Boolean>()
        pendingWrite = def
        ch.writeType = BluetoothGattCharacteristic.WRITE_TYPE_NO_RESPONSE
        ch.value = data
        if (!g.writeCharacteristic(ch)) return@withLock false
        runCatching { withTimeout(5_000) { def.await() } }.getOrDefault(false)
    }

    suspend fun readString(uuid: UUID): String? = read(uuid)?.toString(Charsets.UTF_8)
    suspend fun writeString(uuid: UUID, s: String): Boolean = write(uuid, s.toByteArray(Charsets.UTF_8))
    suspend fun command(cmd: String): Boolean = writeString(CMD, cmd)

    private val callback = object : BluetoothGattCallback() {
        override fun onConnectionStateChange(g: BluetoothGatt, status: Int, newState: Int) {
            if (newState == BluetoothProfile.STATE_CONNECTED) {
                g.requestMtu(247)
            } else if (newState == BluetoothProfile.STATE_DISCONNECTED) {
                setupDone?.complete(false)
                pendingRead?.cancel()
                pendingWrite?.complete(false)
                pendingDesc?.complete(false)
                if (gatt == g) {
                    runCatching { g.close() }
                    gatt = null
                    _state.value = ConnState.IDLE
                }
            }
        }

        override fun onMtuChanged(g: BluetoothGatt, mtu: Int, status: Int) {
            Log.i(TAG, "MTU $mtu")
            if (status == BluetoothGatt.GATT_SUCCESS) this@GaugeBle.mtu = mtu
            g.discoverServices()
        }

        override fun onServicesDiscovered(g: BluetoothGatt, status: Int) {
            setupDone?.complete(status == BluetoothGatt.GATT_SUCCESS && g.getService(SERVICE) != null)
        }

        @Deprecated("Deprecated in Java")
        override fun onCharacteristicRead(g: BluetoothGatt, ch: BluetoothGattCharacteristic, status: Int) {
                val v = ch.value ?: ByteArray(0)
            if (status == BluetoothGatt.GATT_SUCCESS) pendingRead?.complete(v) else pendingRead?.cancel()
        }

        override fun onCharacteristicRead(g: BluetoothGatt, ch: BluetoothGattCharacteristic, value: ByteArray, status: Int) {
            if (status == BluetoothGatt.GATT_SUCCESS) pendingRead?.complete(value) else pendingRead?.cancel()
        }

        override fun onCharacteristicWrite(g: BluetoothGatt, ch: BluetoothGattCharacteristic, status: Int) {
            pendingWrite?.complete(status == BluetoothGatt.GATT_SUCCESS)
        }

        override fun onDescriptorWrite(g: BluetoothGatt, d: BluetoothGattDescriptor, status: Int) {
            pendingDesc?.complete(status == BluetoothGatt.GATT_SUCCESS)
        }

        @Deprecated("Deprecated in Java")
        override fun onCharacteristicChanged(g: BluetoothGatt, ch: BluetoothGattCharacteristic) {
                if (ch.uuid == LIVE) _live.value = ch.value?.copyOf()
        }

        override fun onCharacteristicChanged(g: BluetoothGatt, ch: BluetoothGattCharacteristic, value: ByteArray) {
            if (ch.uuid == LIVE) _live.value = value.copyOf()
        }
    }
}
