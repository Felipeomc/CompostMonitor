# CompostMonitor IoT — Product Requirements Document

## 1. Visão geral

Sistema IoT para monitoramento e controle automatizado de composteiras, utilizando ESP8266 NodeMCU para coleta de dados ambientais (temperatura e umidade) e acionamento de bomba d'água, com dashboard web responsivo hospedado no Render.

## 2. Problema

A compostagem eficiente depende de faixas específicas de temperatura e umidade em cada fase do processo. Sem monitoramento contínuo, o operador não tem visibilidade sobre o estado da composteira, resultando em:

- Decomposição lenta por falta de umidade (microorganismos não proliferam)
- Perda de calor por excesso de umidade
- Impossibilidade de identificar a fase atual do processo
- Irrigação manual ineficiente e inconsistente

## 3. Solução

### 3.1 Componentes

| Componente | Tecnologia | Função |
|---|---|---|
| Sensor | DHT22 | Mede temperatura (°C) e umidade relativa (%) |
| Microcontrolador | ESP8266 NodeMCU | Coleta dados do sensor, envia via WiFi, aciona relay |
| Relay | Módulo relay 5V | Liga/desliga bomba d'água 12V |
| Backend | Flask (Python) | API REST, lógica de automação, armazenamento JSON |
| Frontend | HTML/CSS/JS | Dashboard responsivo com gauges, gráficos e controles |
| Hospedagem | Render (free tier) | Serve a aplicação web |

### 3.2 Fases da compostagem

| Fase | Temperatura | Duração típica | Descrição |
|---|---|---|---|
| Mesófila inicial | 25–45 °C | 1–5 dias | Bactérias mesófilas iniciam decomposição |
| Termófila | 45–70 °C | 5–30 dias | Pico de atividade microbiana, eliminação de patógenos |
| Resfriamento | 45–25 °C | 2–4 semanas | Desaceleração, fungos e actinomicetos atuam |
| Maturação | < 25 °C | 4–12 semanas | Humificação, composto estabiliza |

### 3.3 Lógica de irrigação automática

- **Liga bomba**: umidade < 40%
- **Desliga bomba**: umidade ≥ 55%
- **Histerese**: 15 pontos percentuais para evitar liga/desliga rápido
- **Duração máxima**: bomba liga por no máximo 60 segundos por ciclo
- **Cooldown**: mínimo 5 minutos entre acionamentos

## 4. Arquitetura

```
┌─────────────────────────────────────────┐
│         COMPOSTEIRA (Hardware)           │
│                                         │
│  DHT22 ──► ESP8266 ──► Relay ──► Bomba  │
│              │  ▲                        │
└──────────────│──│────────────────────────┘
               │  │  WiFi (HTTP)
               ▼  │
┌──────────────────────────────────────────┐
│         RENDER (Cloud)                   │
│                                          │
│  Flask Backend                           │
│  ├── POST /api/data   (recebe leituras)  │
│  ├── GET  /api/data   (histórico)        │
│  ├── GET  /api/status (estado atual)     │
│  ├── POST /api/pump   (controle manual)  │
│  ├── POST /api/config (ajustar limites)  │
│  ├── GET  /           (serve dashboard)  │
│  └── data.json        (persistência)     │
│                                          │
└──────────────────────────────────────────┘
               │
               ▼
┌──────────────────────────────────────────┐
│     NAVEGADOR MOBILE (Frontend)          │
│                                          │
│  ├── Gauges (temperatura + umidade)      │
│  ├── Indicador de fase da compostagem    │
│  ├── Gráfico histórico (Chart.js)        │
│  ├── Controle da bomba (auto/manual)     │
│  └── Alertas e notificações              │
│                                          │
└──────────────────────────────────────────┘
```

## 5. Endpoints da API

### POST /api/data
Recebe leitura do ESP8266.
```json
{
  "temperature": 45.2,
  "humidity": 52.3,
  "device_id": "composteira-01"
}
```
Resposta:
```json
{
  "status": "ok",
  "pump_command": "OFF",
  "timestamp": "2026-03-27T14:30:00Z"
}
```

### GET /api/data?limit=100
Retorna histórico de leituras.

### GET /api/status
Retorna estado atual: última leitura, fase detectada, estado da bomba, configuração.

### POST /api/pump
Controle manual da bomba: `{"action": "ON"}` ou `{"action": "OFF"}`.

### POST /api/config
Atualiza limites: `{"humidity_low": 40, "humidity_high": 55, "pump_max_seconds": 60}`.

## 6. Requisitos não-funcionais

- **Disponibilidade**: Render free tier (cold start aceitável)
- **Armazenamento**: JSON em arquivo (sem banco de dados)
- **Frequência**: leitura a cada 30 segundos
- **Retenção**: últimas 2880 leituras (~24h)
- **Responsividade**: dashboard otimizado para mobile
- **Segurança**: API key simples no header para autenticação do ESP8266

## 7. Roadmap futuro

- Múltiplas composteiras (multi-device)
- Push notifications via Telegram/WhatsApp
- Exportação CSV do histórico
- Gráficos comparativos entre ciclos de compostagem
- Integração com previsão do tempo (evitar irrigar antes de chuva)
