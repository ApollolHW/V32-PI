#include <WiFi.h>
#include <PubSubClient.h>   // biblioteca "PubSubClient" (Nick O'Leary)
#include "esp_camera.h"
#include "esp_http_server.h"

// ================== CONFIGURE AQUI ==================
const char* WIFI_SSID  = "projetoIntegrador";
const char* WIFI_SENHA = "integrador";

// Computador que roda o broker MQTT e o Node-RED (dashboard)
const char* BROKER_IP    = "192.168.0.101";
const int   BROKER_PORTA = 1883;

// ID da nossa equipe
const int EQUIPE_ID = 12;

// ---------- IP FIXO DA CAMERA ----------
IPAddress IP_FIXO(192, 168, 0, 150);
IPAddress GATEWAY(192, 168, 0, 1);
IPAddress MASCARA(255, 255, 255, 0);

// ---------- AJUSTES PARA SINAL FRACO (menos dados) ----------
// Resolução: FRAMESIZE_QQVGA = 160x120 (mais leve)
//            FRAMESIZE_HQVGA = 240x176
//            FRAMESIZE_QVGA  = 320x240 (original)
#define RESOLUCAO        FRAMESIZE_QQVGA
// Qualidade JPEG: número MAIOR = imagem mais comprimida = pacote menor (10 a 63)
#define QUALIDADE_JPEG   40
// Intervalo mínimo entre quadros em ms (100 = ~10 quadros/s; 150 = ~6 quadros/s)
#define INTERVALO_QUADRO_MS 33
// ====================================================

// ---------- Pinos da ESP32-CAM (modelo AI Thinker) ----------
#define PWDN_GPIO_NUM   32
#define RESET_GPIO_NUM  -1
#define XCLK_GPIO_NUM    0
#define SIOD_GPIO_NUM   26
#define SIOC_GPIO_NUM   27
#define Y9_GPIO_NUM     35
#define Y8_GPIO_NUM     34
#define Y7_GPIO_NUM     39
#define Y6_GPIO_NUM     36
#define Y5_GPIO_NUM     21
#define Y4_GPIO_NUM     19
#define Y3_GPIO_NUM     18
#define Y2_GPIO_NUM      5
#define VSYNC_GPIO_NUM  25
#define HREF_GPIO_NUM   23
#define PCLK_GPIO_NUM   22

#define FLASH_LED_PIN    4

// Pacote binario enviado por MQTT: 4 bytes de IP + 2 bytes de porta = 6 bytes
struct __attribute__((packed)) PacoteCamera {
  uint8_t  ip[4];
  uint16_t porta;     // little-endian (padrao do ESP32)
};

String ID_EQUIPE;   // "12"

WiFiClient rede;
PubSubClient mqtt(rede);
httpd_handle_t httpPagina = NULL;
httpd_handle_t httpStream = NULL;

#define PART_BOUNDARY "123456789000000000000987654321"
static const char* STREAM_CONTENT_TYPE = "multipart/x-mixed-replace;boundary=" PART_BOUNDARY;
// Delimitador + cabeçalho da parte em UM único envio (menos pacotes TCP por quadro)
static const char* STREAM_PART =
  "\r\n--" PART_BOUNDARY "\r\nContent-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n";

// ---------- Stream MJPEG: http://192.168.0.150:81/stream ----------
static esp_err_t streamHandler(httpd_req_t* req) {
  esp_err_t res = httpd_resp_set_type(req, STREAM_CONTENT_TYPE);
  if (res != ESP_OK) return res;
  httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
  httpd_resp_set_hdr(req, "X-Equipe-ID", ID_EQUIPE.c_str());

  char cabecalho[128];
  while (true) {
    unsigned long inicio = millis();

    camera_fb_t* fb = esp_camera_fb_get();
    if (!fb) { res = ESP_FAIL; break; }

    size_t n = snprintf(cabecalho, sizeof(cabecalho), STREAM_PART, (unsigned)fb->len);
    res = httpd_resp_send_chunk(req, cabecalho, n);
    if (res == ESP_OK) {
      res = httpd_resp_send_chunk(req, (const char*)fb->buf, fb->len);
    }
    esp_camera_fb_return(fb);
    if (res != ESP_OK) break;   // quem estava vendo desconectou

    // Limita a taxa de quadros para não congestionar o Wi-Fi fraco
    unsigned long gasto = millis() - inicio;
    if (gasto < INTERVALO_QUADRO_MS) {
      vTaskDelay(pdMS_TO_TICKS(INTERVALO_QUADRO_MS - gasto));
    }
  }
  return res;
}

// ---------- Página de teste: http://192.168.0.150/ ----------
static esp_err_t paginaHandler(httpd_req_t* req) {
  String html =
    "<!DOCTYPE html><html><head><meta charset='utf-8'>"
    "<meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<title>Camera equipe " + ID_EQUIPE + "</title><style>"
    "html,body{margin:0;height:100%;background:#000;color:#fff;font-family:sans-serif}"
    "img{width:100%;height:calc(100% - 32px);object-fit:contain}"
    "p{margin:0;height:32px;line-height:32px;text-align:center}"
    "</style></head><body><p>Equipe " + ID_EQUIPE + "</p>"
    "<img src='http://" + WiFi.localIP().toString() + ":81/stream'></body></html>";
  httpd_resp_set_type(req, "text/html; charset=utf-8");
  return httpd_resp_send(req, html.c_str(), html.length());
}

void iniciarServidores() {
  httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
  cfg.send_wait_timeout = 5;      // tolera mais tempo em sinal fraco
  cfg.lru_purge_enable  = true;   // derruba conexões travadas em vez de recusar novas

  httpd_uri_t uriPagina = { "/", HTTP_GET, paginaHandler, NULL };
  cfg.server_port = 80;
  if (httpd_start(&httpPagina, &cfg) == ESP_OK) {
    httpd_register_uri_handler(httpPagina, &uriPagina);
  }

  httpd_uri_t uriStream = { "/stream", HTTP_GET, streamHandler, NULL };
  cfg.server_port = 81;
  cfg.ctrl_port  += 1;   // a segunda instância precisa de outra porta de controle
  if (httpd_start(&httpStream, &cfg) == ESP_OK) {
    httpd_register_uri_handler(httpStream, &uriStream);
  }
}

// ---------- Camera (OV3660, JPEG, XCLK 20 MHz) ----------
bool tentarCamera(int modo) {
  camera_config_t c = {};   // zera todos os campos (evita lixo de memória)
  c.ledc_channel = LEDC_CHANNEL_0;
  c.ledc_timer   = LEDC_TIMER_0;
  c.pin_d0 = Y2_GPIO_NUM;  c.pin_d1 = Y3_GPIO_NUM;
  c.pin_d2 = Y4_GPIO_NUM;  c.pin_d3 = Y5_GPIO_NUM;
  c.pin_d4 = Y6_GPIO_NUM;  c.pin_d5 = Y7_GPIO_NUM;
  c.pin_d6 = Y8_GPIO_NUM;  c.pin_d7 = Y9_GPIO_NUM;
  c.pin_xclk  = XCLK_GPIO_NUM;
  c.pin_pclk  = PCLK_GPIO_NUM;
  c.pin_vsync = VSYNC_GPIO_NUM;
  c.pin_href  = HREF_GPIO_NUM;
  c.pin_sccb_sda = SIOD_GPIO_NUM;
  c.pin_sccb_scl = SIOC_GPIO_NUM;
  c.pin_pwdn  = PWDN_GPIO_NUM;
  c.pin_reset = RESET_GPIO_NUM;
  c.xclk_freq_hz = 20000000;
  c.pixel_format = PIXFORMAT_JPEG;
  c.grab_mode    = CAMERA_GRAB_LATEST;  // sempre o quadro mais novo (menos atraso)
  c.frame_size   = RESOLUCAO;
  c.jpeg_quality = QUALIDADE_JPEG;

  if (modo == 0) {                      // 2 buffers na PSRAM
    c.fb_count     = 2;
    c.fb_location  = CAMERA_FB_IN_PSRAM;
  } else if (modo == 1) {               // 1 buffer na PSRAM
    c.fb_count     = 1;
    c.fb_location  = CAMERA_FB_IN_PSRAM;
    c.grab_mode    = CAMERA_GRAB_WHEN_EMPTY;
  } else {                              // memória comum
    c.fb_count     = 1;
    c.fb_location  = CAMERA_FB_IN_DRAM;
    c.grab_mode    = CAMERA_GRAB_WHEN_EMPTY;
  }

  esp_err_t err = esp_camera_init(&c);
  if (err != ESP_OK) {
    Serial.printf("Erro ao iniciar a camera (modo %d): 0x%x\n", modo, err);
    esp_camera_deinit();
    return false;
  }

  // Orientação mantida: inverte na vertical, sem espelhar
  sensor_t* s = esp_camera_sensor_get();
  s->set_vflip(s, 1);
  s->set_hmirror(s, 0);
  return true;
}

bool iniciarCamera() {
  Serial.println(psramFound() ? "PSRAM encontrada" : "PSRAM NAO encontrada");

  if (psramFound()) {
    if (tentarCamera(0)) { Serial.println("Camera: 2 buffers (PSRAM)"); return true; }
    if (tentarCamera(1)) { Serial.println("Camera: 1 buffer (PSRAM)");  return true; }
  }
  if (tentarCamera(2)) { Serial.println("Camera: reduzido (sem PSRAM)"); return true; }
  return false;
}

// ---------- Wi-Fi e MQTT (sem travar o loop) ----------
unsigned long ultimaTentativaWiFi = 0;
bool wifiAnunciado = false;
void conectarWiFi() {
  if (WiFi.status() == WL_CONNECTED) {
    if (!wifiAnunciado) {   // mostra o IP toda vez que conectar
      wifiAnunciado = true;
      Serial.print("Wi-Fi ok. IP da camera: ");
      Serial.println(WiFi.localIP());
      Serial.print("Use no dashboard: http://");
      Serial.print(WiFi.localIP());
      Serial.println(":81/stream");
    }
    return;
  }
  wifiAnunciado = false;
  if (millis() - ultimaTentativaWiFi < 5000) return;
  ultimaTentativaWiFi = millis();
  Serial.println("Conectando ao Wi-Fi...");
  WiFi.begin(WIFI_SSID, WIFI_SENHA);
}

// O MQTT só avisa que a camera da equipe esta online (nao envia imagem).
// Payload binario: struct PacoteCamera (IP + porta = 6 bytes).
unsigned long ultimaTentativaMQTT = 0;
void conectarMQTT() {
  if (WiFi.status() != WL_CONNECTED) return;
  if (mqtt.connected() || millis() - ultimaTentativaMQTT < 2000) return;
  ultimaTentativaMQTT = millis();

  Serial.print("Conectando ao broker... ");
  String idCliente = ID_EQUIPE + "_camera";   // ID único no broker
  if (mqtt.connect(idCliente.c_str())) {
    Serial.println("ok");

    PacoteCamera pkt;
    IPAddress ip = WiFi.localIP();
    for (int i = 0; i < 4; i++) pkt.ip[i] = ip[i];
    pkt.porta = 81;
    mqtt.publish(ID_EQUIPE.c_str(), (const uint8_t*)&pkt, sizeof(pkt), true);  // tópico "12", retido, 6 bytes
  } else {
    Serial.print("falhou, rc="); Serial.println(mqtt.state());
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(FLASH_LED_PIN, OUTPUT);
  digitalWrite(FLASH_LED_PIN, LOW);

  ID_EQUIPE = String(EQUIPE_ID);

  if (!iniciarCamera()) {
    delay(3000);
    ESP.restart();
  }

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);                              // menos atraso no vídeo
  WiFi.config(IP_FIXO, GATEWAY, MASCARA, GATEWAY);   // IP fixo
  WiFi.begin(WIFI_SSID, WIFI_SENHA);
  WiFi.setTxPower(WIFI_POWER_19_5dBm);               // potência máxima de transmissão (mais alcance)

  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) {
    delay(300);
    Serial.print(".");
  }
  Serial.println();

  iniciarServidores();

  mqtt.setServer(BROKER_IP, BROKER_PORTA);
}

void loop() {
  conectarWiFi();
  conectarMQTT();
  mqtt.loop();
  delay(10);
}
