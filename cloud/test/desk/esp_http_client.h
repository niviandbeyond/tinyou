#pragma once
enum { HTTP_METHOD_POST };
struct esp_http_client_config_t { const char *url, *cert_pem; int method, timeout_ms; bool disable_auto_redirect; };
struct Http;
typedef Http* esp_http_client_handle_t;
esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t*);
int esp_http_client_set_header(esp_http_client_handle_t, const char*, const char*);
int esp_http_client_open(esp_http_client_handle_t, int);
int esp_http_client_write(esp_http_client_handle_t, const char*, int);
int esp_http_client_fetch_headers(esp_http_client_handle_t);
int esp_http_client_get_status_code(esp_http_client_handle_t);
int esp_http_client_read(esp_http_client_handle_t, char*, int);
void esp_http_client_cleanup(esp_http_client_handle_t);
