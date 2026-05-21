#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>

// ── Pinos ────────────────────────────────────────────────
#define TRIGGER_PIN 5
#define ECHO_PIN    18

// ── Wi-Fi ────────────────────────────────────────────────
const char* WIFI_SSID     = "Wokwi-GUEST";
const char* WIFI_PASSWORD = "";

// ── Adafruit IO ──────────────────────────────────────────
const char* MQTT_SERVER   = "io.adafruit.com";
const int   MQTT_PORT     = 1883;
const char* MQTT_USER     = "SEU_USUARIO_ADAFRUIT";
const char* MQTT_PASSWORD = "SUA_CHAVE_AIO";
const char* MQTT_FEED     = "joaozin/feeds/nivel-agua";

// ── Configuração da caixa ────────────────────────────────
const float ALTURA_CAIXA_CM = 100.0;
const float NIVEL_ALERTA    = 20.0;

// ── Intervalo de envio ───────────────────────────────────
const long INTERVALO = 5000;
unsigned long ultimoEnvio = 0;

WiFiClient espClient;
PubSubClient client(espClient);

// ────────────────────────────────────────────────────────
void conectarWiFi() {
  Serial.print("Conectando ao Wi-Fi");
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  int tentativas = 0;
  while (WiFi.status() != WL_CONNECTED && tentativas < 20) {
    delay(500);
    Serial.print(".");
    tentativas++;
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nWi-Fi conectado! IP: " + WiFi.localIP().toString());
  } else {
    Serial.println("\nFalha no Wi-Fi — rodando sem conexao");
  }
}

void conectarMQTT() {
  int tentativas = 0;
  while (!client.connected() && tentativas < 5) {
    Serial.print("Conectando ao broker MQTT...");
    if (client.connect("ESP32-CaixaAgua", MQTT_USER, MQTT_PASSWORD)) {
      Serial.println("conectado!");
    } else {
      Serial.print("Falhou (codigo ");
      Serial.print(client.state());
      Serial.println(") — tentando novamente em 3s");
      delay(3000);
      tentativas++;
    }
  }
}

float medirDistancia() {
  digitalWrite(TRIGGER_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIGGER_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIGGER_PIN, LOW);

  long duracao = pulseIn(ECHO_PIN, HIGH, 30000);

  if (duracao == 0) return -1;
  return duracao * 0.034 / 2.0;
}

float calcularNivel(float distancia) {
  if (distancia < 0) return -1;
  float nivel = ((ALTURA_CAIXA_CM - distancia) / ALTURA_CAIXA_CM) * 100.0;
  return constrain(nivel, 0.0, 100.0);
}

void publicarNivel(float nivel) {
  char payload[10];
  dtostrf(nivel, 4, 1, payload);

  if (client.publish(MQTT_FEED, payload)) {
    Serial.print("Publicado na Adafruit IO: ");
    Serial.print(payload);
    Serial.println("%");
    Serial.println("---------------------------------------");
  } else {
    Serial.println("Falha ao publicar — reconectando...");
    conectarMQTT();
  }
}

// ────────────────────────────────────────────────────────
void setup() {
  Serial.begin(115200);
  pinMode(TRIGGER_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);

  Serial.println("=== Monitor de Caixa D'agua ===");
  Serial.println("Altura configurada: " + String(ALTURA_CAIXA_CM) + " cm");
  Serial.println("Alerta em: " + String(NIVEL_ALERTA) + "%");
  Serial.println("--------------------------------");

  conectarWiFi();

  client.setServer(MQTT_SERVER, MQTT_PORT);
  if (WiFi.status() == WL_CONNECTED) {
    conectarMQTT();
  }
}

void loop() {
  // Mantém conexões vivas
  if (WiFi.status() != WL_CONNECTED) conectarWiFi();
  if (WiFi.status() == WL_CONNECTED && !client.connected()) conectarMQTT();
  client.loop();

  unsigned long agora = millis();
  if (agora - ultimoEnvio >= INTERVALO) {
    ultimoEnvio = agora;

    float distancia = medirDistancia();
    float nivel     = calcularNivel(distancia);

    if (distancia < 0) {
      Serial.println("[ERRO] Sem leitura do sensor");
      return;
    }

    // Log no Serial
    Serial.print("Distancia: ");
    Serial.print(distancia, 1);
    Serial.print(" cm  |  Nivel: ");
    Serial.print(nivel, 1);
    Serial.print("%");

    if (nivel < NIVEL_ALERTA) {
      Serial.print("  <<< ALERTA: nivel baixo!");
    }
    Serial.println();

    // Envia para Adafruit IO
    if (client.connected()) {
      publicarNivel(nivel);
    } else {
      Serial.println("(sem MQTT — dado nao enviado)");
    }
  }
}