#include "wifi_srv.h"

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <sys/stat.h>

#include "esp_log.h"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_mac.h"
#include "esp_random.h"
#include "esp_http_server.h"
#include "esp_ota_ops.h"
#include "esp_app_desc.h"
#include "esp_timer.h"
#include "esp_system.h"
#include "esp_heap_caps.h"
#include "nvs.h"

static const char *TAG = "wifi";

#define BOOT_TMP   "/data/boot.tmp"
#define BOOT_PATH  "/data/boot.png"
#define BOOT_MAX   (1536 * 1024)
#define RX_CHUNK   4096

static bool s_inited;
static bool s_on;
static volatile bool s_ota_busy;
static httpd_handle_t s_http;
static char s_ssid[24];
static char s_pass[16];

static void creds_init(void);

const char *wifi_srv_ssid(void)
{
    if (!s_ssid[0]) {
        creds_init();
    }
    return s_ssid;
}

const char *wifi_srv_pass(void)
{
    if (!s_ssid[0]) {
        creds_init();
    }
    return s_pass;
}

bool wifi_srv_is_on(void) { return s_on; }
bool wifi_srv_ota_busy(void) { return s_ota_busy; }

/* Lozinka se generira jednom i pamti u NVS-u */
static void creds_init(void)
{
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
    snprintf(s_ssid, sizeof(s_ssid), "TTGauge-%02X%02X", mac[4], mac[5]);

    nvs_handle_t h;
    size_t len = sizeof(s_pass);
    if (nvs_open("wifi", NVS_READWRITE, &h) == ESP_OK) {
        if (nvs_get_str(h, "pass", s_pass, &len) != ESP_OK || strlen(s_pass) < 8) {
            static const char alphabet[] = "abcdefghjkmnpqrstuvwxyz23456789";
            for (int i = 0; i < 10; i++) {
                s_pass[i] = alphabet[esp_random() % (sizeof(alphabet) - 1)];
            }
            s_pass[10] = 0;
            nvs_set_str(h, "pass", s_pass);
            nvs_commit(h);
        }
        nvs_close(h);
    } else {
        strcpy(s_pass, "ttgauge2008");
    }
}

/* ---------- HTTP ---------- */

static esp_err_t info_get(httpd_req_t *req)
{
    const esp_app_desc_t *d = esp_app_get_description();
    char buf[160];
    snprintf(buf, sizeof(buf), "{\"fw\":\"%s\",\"boot_custom\":%s}", d->version,
             (access(BOOT_PATH, F_OK) == 0) ? "true" : "false");
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, buf);
}

static esp_err_t boot_post(httpd_req_t *req)
{
    if (req->content_len < 64 || req->content_len > BOOT_MAX) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "bad size");
    }
    FILE *f = fopen(BOOT_TMP, "wb");
    if (!f) {
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "storage");
    }
    char *buf = malloc(RX_CHUNK);
    if (!buf) {
        fclose(f);
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "mem");
    }
    size_t left = req->content_len;
    bool first = true;
    bool ok = true;
    while (left > 0) {
        int r = httpd_req_recv(req, buf, left < RX_CHUNK ? left : RX_CHUNK);
        if (r == HTTPD_SOCK_ERR_TIMEOUT) {
            continue;
        }
        if (r <= 0) {
            ok = false;
            break;
        }
        if (first) {
            first = false;
            static const uint8_t png_sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
            if (r < 8 || memcmp(buf, png_sig, 8) != 0) {
                ok = false;
                break;
            }
        }
        if (fwrite(buf, 1, r, f) != (size_t)r) {
            ok = false;
            break;
        }
        left -= r;
    }
    free(buf);
    fclose(f);
    if (!ok) {
        remove(BOOT_TMP);
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "upload failed or not PNG");
    }
    remove(BOOT_PATH);
    if (rename(BOOT_TMP, BOOT_PATH) != 0) {
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "rename");
    }
    ESP_LOGI(TAG, "Nova boot slika: %u B", (unsigned)req->content_len);
    return httpd_resp_sendstr(req, "{\"ok\":true}");
}

static esp_err_t boot_delete(httpd_req_t *req)
{
    remove(BOOT_PATH);
    return httpd_resp_sendstr(req, "{\"ok\":true}");
}

static void restart_cb(void *arg)
{
    (void)arg;
    esp_restart();
}

static esp_err_t ota_post(httpd_req_t *req)
{
    const esp_partition_t *part = esp_ota_get_next_update_partition(NULL);
    if (!part || req->content_len < 1024 || req->content_len > part->size) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "bad size");
    }
    esp_ota_handle_t h;
    if (esp_ota_begin(part, req->content_len, &h) != ESP_OK) {
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "ota begin");
    }
    s_ota_busy = true;
    char *buf = malloc(RX_CHUNK);
    size_t left = req->content_len;
    bool ok = buf != NULL;
    while (ok && left > 0) {
        int r = httpd_req_recv(req, buf, left < RX_CHUNK ? left : RX_CHUNK);
        if (r == HTTPD_SOCK_ERR_TIMEOUT) {
            continue;
        }
        if (r <= 0 || esp_ota_write(h, buf, r) != ESP_OK) {
            ok = false;
            break;
        }
        left -= r;
    }
    free(buf);
    if (!ok) {
        esp_ota_abort(h);
        s_ota_busy = false;
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "ota write");
    }
    if (esp_ota_end(h) != ESP_OK || esp_ota_set_boot_partition(part) != ESP_OK) {
        s_ota_busy = false;
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "image invalid");
    }
    ESP_LOGI(TAG, "Novi firmware upisan u %s, ponovno pokretanje", part->label);
    httpd_resp_sendstr(req, "{\"ok\":true,\"restart\":true}");

    static esp_timer_handle_t t;
    const esp_timer_create_args_t args = {.callback = restart_cb, .name = "ota_rst"};
    if (esp_timer_create(&args, &t) == ESP_OK) {
        esp_timer_start_once(t, 1500 * 1000);
    }
    return ESP_OK;
}

static void http_start(void)
{
    if (s_http) {
        return;
    }
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.stack_size = 8192;
    cfg.recv_wait_timeout = 15;
    cfg.send_wait_timeout = 15;
    if (httpd_start(&s_http, &cfg) != ESP_OK) {
        ESP_LOGE(TAG, "HTTP server nije pokrenut");
        s_http = NULL;
        return;
    }
    static const httpd_uri_t uris[] = {
        {.uri = "/info", .method = HTTP_GET, .handler = info_get},
        {.uri = "/boot", .method = HTTP_POST, .handler = boot_post},
        {.uri = "/boot", .method = HTTP_DELETE, .handler = boot_delete},
        {.uri = "/ota", .method = HTTP_POST, .handler = ota_post},
    };
    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); i++) {
        httpd_register_uri_handler(s_http, &uris[i]);
    }
}

/* ---------- WiFi ---------- */

static char s_err[40];

const char *wifi_srv_err(void)
{
    return s_err;
}

static esp_err_t fail(const char *what, esp_err_t e)
{
    snprintf(s_err, sizeof(s_err), "%s: %s", what, esp_err_to_name(e));
    ESP_LOGE(TAG, "%s (slobodno interno %u B)", s_err,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    return e;
}

esp_err_t wifi_srv_start(void)
{
    if (s_on) {
        return ESP_OK;
    }
    if (!s_inited) {
        if (!s_ssid[0]) {
            creds_init();
        }
        esp_err_t e = esp_netif_init();
        if (e != ESP_OK && e != ESP_ERR_INVALID_STATE) {
            return fail("netif", e);
        }
        e = esp_event_loop_create_default();
        if (e != ESP_OK && e != ESP_ERR_INVALID_STATE) {
            return fail("event", e);
        }
        static esp_netif_t *s_ap;
        if (!s_ap) {
            s_ap = esp_netif_create_default_wifi_ap();
        }
        wifi_init_config_t wcfg = WIFI_INIT_CONFIG_DEFAULT();
        esp_err_t err = esp_wifi_init(&wcfg);
        if (err != ESP_OK) {
            return fail("wifi_init", err);
        }
        esp_wifi_set_storage(WIFI_STORAGE_RAM);
        s_inited = true;
    }

    wifi_config_t ap = {0};
    strncpy((char *)ap.ap.ssid, s_ssid, sizeof(ap.ap.ssid) - 1);
    ap.ap.ssid_len = strlen(s_ssid);
    strncpy((char *)ap.ap.password, s_pass, sizeof(ap.ap.password) - 1);
    ap.ap.channel = 6;
    ap.ap.max_connection = 2;
    ap.ap.authmode = WIFI_AUTH_WPA2_PSK;
    ap.ap.pmf_cfg.required = false;

    esp_err_t err = esp_wifi_set_mode(WIFI_MODE_AP);
    if (err != ESP_OK) {
        return fail("mode", err);
    }
    err = esp_wifi_set_config(WIFI_IF_AP, &ap);
    if (err != ESP_OK) {
        return fail("config", err);
    }
    err = esp_wifi_start();
    if (err != ESP_OK) {
        return fail("start", err);
    }
    s_err[0] = 0;
    http_start();
    s_on = true;
    ESP_LOGI(TAG, "WiFi ukljucen: %s", s_ssid);
    return ESP_OK;
}

void wifi_srv_stop(void)
{
    if (!s_on || s_ota_busy) {
        return;
    }
    if (s_http) {
        httpd_stop(s_http);
        s_http = NULL;
    }
    esp_wifi_stop();
    s_on = false;
    ESP_LOGI(TAG, "WiFi iskljucen");
}
