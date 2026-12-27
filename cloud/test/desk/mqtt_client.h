#pragma once
#include <cstdint>
enum { MQTT_EVENT_ANY = -1, MQTT_EVENT_CONNECTED, MQTT_EVENT_SUBSCRIBED, MQTT_EVENT_PUBLISHED, MQTT_EVENT_DISCONNECTED, MQTT_EVENT_DATA, MQTT_EVENT_ERROR };
typedef const char* esp_event_base_t;
struct esp_mqtt_client_config_t {
  struct { struct { const char* uri; } address; struct { const char* certificate; } verification; } broker;
  struct { const char* client_id; struct { const char *certificate, *key; } authentication; } credentials;
  struct { int keepalive; } session;
  struct { int reconnect_timeout_ms; } network;
  struct { int size; } buffer;
  struct { int stack_size; } task;
  struct { uint64_t limit; } outbox;
};
struct esp_mqtt_error_t { int esp_tls_last_esp_err, esp_tls_stack_err; };
struct esp_mqtt_event_t { int msg_id; char* data; int data_len, total_data_len, current_data_offset; esp_mqtt_error_t* error_handle; };
typedef esp_mqtt_event_t* esp_mqtt_event_handle_t;
struct Mqtt;
typedef Mqtt* esp_mqtt_client_handle_t;
esp_mqtt_client_handle_t esp_mqtt_client_init(const esp_mqtt_client_config_t*);
int esp_mqtt_client_register_event(esp_mqtt_client_handle_t, int, void (*)(void*, esp_event_base_t, int32_t, void*), void*);
int esp_mqtt_client_start(esp_mqtt_client_handle_t);
int esp_mqtt_client_stop(esp_mqtt_client_handle_t);
int esp_mqtt_client_destroy(esp_mqtt_client_handle_t);
int esp_mqtt_client_subscribe_single(esp_mqtt_client_handle_t, const char*, int);
int esp_mqtt_client_enqueue(esp_mqtt_client_handle_t, const char*, const char*, int, int, int, bool);
