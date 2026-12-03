package hr.scyde.ttgauge.net

import android.content.Context
import android.content.Intent
import androidx.core.content.FileProvider
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.io.File

/** Nadogradnja same aplikacije s GitHuba (release "latest"). */
object AppUpdate {
    private const val BASE = "https://github.com/mmzlopasa/ttgauge/releases/download/latest/"

    /** Broj builda najnovije aplikacije ili null. */
    suspend fun latestBuild(): Int? = runCatching {
        FirmwareRepo.download(BASE + "app-version.txt").toString(Charsets.UTF_8).trim().toInt()
    }.getOrNull()

    suspend fun downloadAndInstall(context: Context, progress: (Float) -> Unit) {
        val bytes = FirmwareRepo.download(BASE + "ttgauge.apk", progress)
        val dir = File(context.cacheDir, "updates").apply { mkdirs() }
        val f = File(dir, "ttgauge.apk")
        withContext(Dispatchers.IO) { f.writeBytes(bytes) }
        val uri = FileProvider.getUriForFile(context, context.packageName + ".files", f)
        val i = Intent(Intent.ACTION_VIEW).apply {
            setDataAndType(uri, "application/vnd.android.package-archive")
            addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_ACTIVITY_NEW_TASK)
        }
        context.startActivity(i)
    }
}
