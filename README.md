# CompostMonitor IoT 🌿

Sistema de monitoramento e controle automatizado de composteiras com ESP8266 + Flask.

## Arquitetura

```
ESP8266 (DHT22 + Relay) ──WiFi──► Flask Backend (Render) ◄── Navegador Mobile
```

## Ligações do ESP8266

```
ESP8266 NodeMCU          DHT22
─────────────────       ─────────
D4 (GPIO2)       ◄────  DATA
3.3V             ◄────  VCC
GND              ◄────  GND
                        (Resistor 10kΩ entre VCC e DATA)

ESP8266 NodeMCU          Relay 5V
─────────────────       ─────────
D5 (GPIO14)      ◄────  IN
VIN (5V)         ◄────  VCC
GND              ◄────  GND

Relay COM  ──► Bomba d'água 12V (+)
Relay NO   ──► Fonte 12V (+)
Fonte 12V (-)──► Bomba d'água 12V (-)
```

## Deploy no Render

1. Suba os arquivos para um repositório GitHub:
   - `app.py`
   - `templates/index.html`
   - `requirements.txt`
   - `Procfile`

2. No Render (https://render.com):
   - New → Web Service
   - Conecte o repo GitHub
   - Build Command: `pip install -r requirements.txt`
   - Start Command: `gunicorn app:app`
   - Adicione env var: `COMPOST_API_KEY=sua-chave-secreta`

3. Anote a URL gerada (ex: `https://compostmonitor-xyz.onrender.com`)

## Configurar o ESP8266

1. Instale no Arduino IDE:
   - Board: ESP8266 (via Board Manager)
   - Libraries: `DHT sensor library`, `ArduinoJson`

2. Edite `composteira_esp8266.ino`:
   ```c
   const char* WIFI_SSID  = "SuaRede";
   const char* WIFI_PASS  = "SuaSenha";
   const char* SERVER_URL = "https://compostmonitor-xyz.onrender.com/api/data";
   const char* API_KEY    = "sua-chave-secreta";
   ```

3. Upload via USB para o NodeMCU

## Feedback LED (sem display)

| Padrão LED | Significado |
|---|---|
| 3 blinks rápidos | WiFi conectou |
| 5 blinks lentos | WiFi falhou |
| 1 blink rápido | Dado enviado ok |
| 2 blinks lentos | Erro envio |
| LED aceso fixo | Bomba ligada |
| 1 blink suave/5s | Idle, tudo ok |

## API Endpoints

| Método | Rota | Descrição |
|---|---|---|
| POST | `/api/data` | Recebe leitura do ESP (requer X-API-Key) |
| GET | `/api/data?limit=200` | Histórico de leituras |
| GET | `/api/status` | Estado atual, fase, bomba |
| POST | `/api/pump` | Controle manual bomba |
| POST | `/api/config` | Atualizar limites |
