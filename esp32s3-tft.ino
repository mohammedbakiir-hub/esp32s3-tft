#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <SPI.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <time.h>
#include <math.h>
#include "driver/i2s.h"

// ============================================================
// MB.project | PERSONAL DEVICE CORE
// ESP32-S3 + ST7735 + MAX98357A | Wi-Fi | OTA | Time | Audio UI
// ============================================================

// ------------------------- USER CONFIG ------------------------
const char* DEVICE_NAME = "MB.project";

const char* WIFI_SSID = "Qwerty1";
const char* WIFI_PASS = "zxcvbnm123";

// HTTP Basic Authentication for local firmware maintenance.
const char* OTA_USER = "admin";
const char* OTA_PASS = "11115";

// Indonesia Western Time (WIB, UTC+7)
const long GMT_OFFSET_SEC = 7L * 3600L;
const int DAYLIGHT_OFFSET_SEC = 0;

// --------------------------- TFT PINS -------------------------
#define TFT_CS    13
#define TFT_RST   9
#define TFT_DC    10
#define TFT_MOSI  11
#define TFT_SCLK  12

// --------------------------- AUDIO PINS (I2S) ----------------
#define I2S_LRC   4
#define I2S_BCLK  5
#define I2S_DIN   6
#define I2S_PORT  I2S_NUM_0
constexpr int SAMPLE_RATE = 16000;

Adafruit_ST7735 tft(TFT_CS, TFT_DC, TFT_MOSI, TFT_SCLK, TFT_RST);
WebServer server(80);

// ------------------------ DISPLAY LAYOUT ----------------------
constexpr int SCREEN_W = 128;
constexpr int SCREEN_H = 160;
constexpr int CLK_CX = 64;
constexpr int CLK_CY = 68;
constexpr int CLK_R  = 40;

GFXcanvas16 faceCanvas(SCREEN_W, SCREEN_H);

// ------------------------- COLOR SYSTEM -----------------------
constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

const uint16_t COL_BG        = rgb565(5, 10, 18);
const uint16_t COL_FACE      = rgb565(9, 20, 32);
const uint16_t COL_FACE_HI   = rgb565(14, 29, 43);
const uint16_t COL_GOLD      = rgb565(221, 187, 126);
const uint16_t COL_GOLD_DIM  = rgb565(112, 91, 61);
const uint16_t COL_TICK      = rgb565(76, 99, 116);
const uint16_t COL_IVORY     = rgb565(239, 239, 229);
const uint16_t COL_MUTED     = rgb565(125, 146, 160);
const uint16_t COL_CORAL     = rgb565(222, 104, 99);
const uint16_t COL_GREEN     = rgb565(99, 195, 147);

// -------------------------- RUNTIME ---------------------------
int prevSec = -1;
int prevMin = -1;
int prevHour24 = -1;
int prevDay = -1;
int prevMonth = -1;
int prevYear = -1;

float prevHourAngle = 0.0f;
float prevMinuteAngle = 0.0f;
float prevSecondAngle = 0.0f;
bool handsDrawn = false;

bool timeSynced = false;
bool lastWifiConnected = false;
unsigned long lastTickMs = 0;
unsigned long lastNtpAttemptMs = 0;

bool otaAuthPassed = false;
bool otaUploadStarted = false;
bool otaUploadFinished = false;
bool otaUploadFailed = false;
bool serviceScreenActive = false;

// Audio & UI state
bool alarmBannerActive = false;
unsigned long alarmBannerUntilMs = 0;
char alarmLabel[22] = "";

// ============================================================
// WEB CONSOLE
// ============================================================
const char* consoleHtml = R"rawliteral(
<!DOCTYPE html>
<html lang="id">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1, viewport-fit=cover">
  <meta name="theme-color" content="#07131a">
  <title>MB.project</title>
  <style>
    :root {
      color-scheme: dark;
      --night:#07131a; --deep:#0a1c22; --panel:rgba(12,29,35,.88);
      --line:rgba(174,205,179,.16); --text:#e8eadc; --muted:#91a69e;
      --moss:#91b58a; --glow:#9bd8bd; --amber:#d7b77b; --danger:#e58c83;
    }
    *{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
    body{
      margin:0;min-height:100vh;padding:max(28px,env(safe-area-inset-top)) 18px max(28px,env(safe-area-inset-bottom));
      display:grid;place-items:center;overflow-x:hidden;color:var(--text);
      font-family:Inter,ui-sans-serif,system-ui,-apple-system,"Segoe UI",sans-serif;
      background:
        radial-gradient(ellipse at 48% 5%,rgba(113,167,139,.17),transparent 38%),
        radial-gradient(ellipse at 88% 75%,rgba(49,112,105,.16),transparent 40%),
        linear-gradient(155deg,#071119 0%,#0b2025 54%,#08151b 100%);
    }
    .shell{width:min(100%,470px);position:relative}
    .brand{display:flex;align-items:center;gap:12px;margin:0 2px 28px}
    .mark{
      width:39px;height:39px;display:grid;place-items:center;border-radius:13px;
      border:1px solid rgba(215,183,123,.42);color:var(--amber);
      background:linear-gradient(145deg,rgba(215,183,123,.12),rgba(130,174,146,.06));
      box-shadow:inset 0 0 18px rgba(215,183,123,.07),0 0 24px rgba(113,167,139,.08);
      font-family:Georgia,serif;font-size:19px;
    }
    .brand-name{font-size:13px;font-weight:750;letter-spacing:.12em}
    .brand-sub{margin-top:3px;color:var(--muted);font-size:9px;letter-spacing:.19em}
    .local{margin-left:auto;display:flex;align-items:center;gap:7px;color:#a8cbb4;font-size:9px;letter-spacing:.13em}
    .local-dot{width:6px;height:6px;border-radius:50%;background:#9bd8bd;box-shadow:0 0 10px rgba(155,216,189,.7)}
    .heading{margin:0 2px 19px}
    .eyebrow{color:var(--amber);font-size:9px;font-weight:750;letter-spacing:.22em}
    h1{margin:8px 0 0;font-family:Georgia,"Times New Roman",serif;font-size:clamp(29px,7vw,36px);font-weight:400;letter-spacing:-.035em}
    .meta{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:8px;margin-bottom:13px}
    .meta-item{padding:11px 10px;border:1px solid var(--line);border-radius:12px;background:rgba(10,27,33,.62);backdrop-filter:blur(10px)}
    .meta-label{color:#81968e;font-size:8px;font-weight:750;letter-spacing:.15em}
    .meta-value{margin-top:5px;color:#e4e8dc;font-size:10px;font-weight:700;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
    .card{
      position:relative;overflow:hidden;padding:19px;border:1px solid rgba(174,205,179,.19);border-radius:20px;
      background:linear-gradient(145deg,rgba(17,39,43,.91),rgba(8,24,31,.94));
      box-shadow:0 25px 75px rgba(0,0,0,.34),inset 0 1px rgba(226,239,211,.045);
      backdrop-filter:blur(18px);
    }
    .card:before{content:"";position:absolute;left:18%;right:18%;top:0;height:1px;background:linear-gradient(90deg,transparent,rgba(215,183,123,.6),transparent)}
    .section-head{display:flex;align-items:center;justify-content:space-between;gap:10px;margin-bottom:14px}
    .section-title{font-size:10px;font-weight:800;letter-spacing:.16em}
    .section-tag{color:#a9bd9e;font-size:8px;letter-spacing:.14em}
    .dropzone{
      min-height:153px;padding:20px 14px;border:1px dashed rgba(155,190,157,.42);border-radius:14px;
      display:flex;flex-direction:column;align-items:center;justify-content:center;text-align:center;
      cursor:pointer;background:rgba(3,14,19,.35);transition:border-color .25s,background .25s,transform .25s;
    }
    .dropzone:hover,.dropzone.dragover{border-color:var(--glow);background:rgba(120,176,145,.08);transform:translateY(-1px)}
    .upload-icon{width:42px;height:42px;display:grid;place-items:center;margin-bottom:10px;border-radius:13px;color:var(--amber);background:rgba(215,183,123,.10);box-shadow:0 0 25px rgba(155,216,189,.06)}
    .upload-icon svg{width:21px;height:21px}
    .drop-title{font-size:12px;font-weight:700}
    .drop-hint{margin-top:6px;color:var(--muted);font-size:10px;line-height:1.5}
    input[type=file]{position:absolute;width:1px;height:1px;opacity:0;pointer-events:none}
    .file-row{display:none;align-items:center;gap:10px;margin-top:11px;padding:10px 11px;border:1px solid var(--line);border-radius:11px;background:rgba(3,14,19,.32)}
    .file-row.show{display:flex}
    .file-symbol{width:31px;height:33px;display:grid;place-items:center;border-radius:8px;color:var(--amber);background:rgba(215,183,123,.1);font-size:8px;font-weight:850}
    .file-info{flex:1;min-width:0}.file-name{overflow:hidden;text-overflow:ellipsis;white-space:nowrap;font-size:10px;font-weight:700}
    .file-size{margin-top:3px;color:var(--muted);font-size:9px}.file-check{color:var(--glow);font-size:16px}
    .button{
      width:100%;min-height:47px;margin-top:15px;padding:0 16px;border:1px solid rgba(227,207,162,.22);border-radius:11px;
      color:#17231e;background:linear-gradient(110deg,#c9d3b0,#d8bd89);
      font:inherit;font-size:10px;font-weight:900;letter-spacing:.17em;cursor:pointer;
      box-shadow:0 8px 24px rgba(112,153,119,.13);transition:filter .2s,transform .2s;
    }
    .button:hover:not(:disabled){filter:brightness(1.06);transform:translateY(-1px)}
    .button:active:not(:disabled){transform:translateY(1px)}
    .button:disabled{cursor:not-allowed;opacity:.36;box-shadow:none}
    .progress{display:none;margin-top:16px}.progress.show{display:block}
    .progress-head{display:flex;justify-content:space-between;gap:10px;margin-bottom:8px;color:var(--muted);font-size:9px;letter-spacing:.08em}
    .progress-value{color:var(--amber);font-weight:800;font-variant-numeric:tabular-nums}
    .track{height:5px;overflow:hidden;border-radius:99px;background:rgba(255,255,255,.09)}
    .fill{width:0;height:100%;border-radius:inherit;background:linear-gradient(90deg,#88b89a,#d9bd87);transition:width .16s ease}
    .status{min-height:16px;margin-top:12px;color:var(--muted);font-size:9px;line-height:1.6}
    .status.ok{color:#a8d9b9}.status.err{color:var(--danger)}
    .foot{margin:13px 3px 0;color:#71877f;font-size:9px;line-height:1.6}
    @keyframes slow-drift{from{transform:translate3d(-2%,0,0) scale(1)}to{transform:translate3d(3%,-3%,0) scale(1.08)}}
    @keyframes soft-glimmer{from{opacity:.2}to{opacity:.42}}
    @media(max-width:380px){.card{padding:15px}.meta{gap:6px}.meta-item{padding:9px 7px}.brand{margin-bottom:23px}}
    @media(prefers-reduced-motion:reduce){*,*:before,*:after{animation:none!important;transition:none!important}}
  </style>
</head>
<body>
  <main class="shell">
    <header class="brand">
      <div class="mark">M</div>
      <div><div class="brand-name">MB.project</div><div class="brand-sub">PERSONAL DEVICE</div></div>
      <div class="local"><span class="local-dot"></span>LOCAL</div>
    </header>

    <section class="heading">
      <div class="eyebrow">ESP32-S3</div>
      <h1>Firmware</h1>
    </section>

    <section class="meta" aria-label="Device information">
      <div class="meta-item"><div class="meta-label">BOARD</div><div class="meta-value">ESP32-S3</div></div>
      <div class="meta-item"><div class="meta-label">LINK</div><div class="meta-value">WI-FI</div></div>
      <div class="meta-item"><div class="meta-label">FILE</div><div class="meta-value">.BIN</div></div>
    </section>

    <section class="card">
      <div class="section-head"><div class="section-title">FIRMWARE UPDATE</div><div class="section-tag">OTA</div></div>
      <form id="otaForm">
        <label class="dropzone" id="dropzone" for="fileInput">
          <span class="upload-icon">
            <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">
              <path d="M12 16V4m0 0L7.5 8.5M12 4l4.5 4.5"/><path d="M4 16.5v2A1.5 1.5 0 0 0 5.5 20h13a1.5 1.5 0 0 0 1.5-1.5v-2"/>
            </svg>
          </span>
          <span class="drop-title">Pilih firmware</span>
          <span class="drop-hint">Ketuk untuk memilih file .bin</span>
        </label>
        <input type="file" id="fileInput" name="update" accept=".bin,application/octet-stream">
        <div class="file-row" id="fileRow">
          <div class="file-symbol">BIN</div>
          <div class="file-info"><div class="file-name" id="fileName">-</div><div class="file-size" id="fileSize">-</div></div>
          <div class="file-check">&#10003;</div>
        </div>
        <button class="button" id="uploadBtn" type="submit" disabled>INSTALL</button>
      </form>
      <div class="progress" id="progressWrap">
        <div class="progress-head"><span id="progressLabel">UPLOADING</span><span class="progress-value" id="progressPct">0%</span></div>
        <div class="track"><div class="fill" id="progressFill"></div></div>
      </div>
      <div class="status" id="statusMsg" role="status" aria-live="polite">Menunggu file.</div>
    </section>
    <div class="foot">Pastikan firmware sesuai dengan board. Jangan matikan perangkat selama proses berlangsung.</div>
  </main>

  <script>
    const input = document.getElementById('fileInput');
    const dropzone = document.getElementById('dropzone');
    const fileRow = document.getElementById('fileRow');
    const fileName = document.getElementById('fileName');
    const fileSize = document.getElementById('fileSize');
    const uploadBtn = document.getElementById('uploadBtn');
    const form = document.getElementById('otaForm');
    const progressWrap = document.getElementById('progressWrap');
    const progressFill = document.getElementById('progressFill');
    const progressPct = document.getElementById('progressPct');
    const progressLabel = document.getElementById('progressLabel');
    const statusMsg = document.getElementById('statusMsg');
    let selectedFile = null;

    function formatBytes(bytes) {
      return bytes >= 1048576 ? (bytes / 1048576).toFixed(2) + ' MB' : (bytes / 1024).toFixed(1) + ' KB';
    }
    function setStatus(message, type = '') {
      statusMsg.className = 'status' + (type ? ' ' + type : '');
      statusMsg.textContent = message;
    }
    function selectFile(file) {
      if (!file) return;
      if (!/\.bin$/i.test(file.name)) {
        selectedFile = null; input.value = ''; fileRow.classList.remove('show');
        uploadBtn.disabled = true; setStatus('Pilih file firmware .bin.', 'err'); return;
      }
      selectedFile = file; fileName.textContent = file.name; fileSize.textContent = formatBytes(file.size);
      fileRow.classList.add('show'); uploadBtn.disabled = false; progressWrap.classList.remove('show');
      setStatus('Firmware siap dipasang.');
    }
    input.addEventListener('change', () => selectFile(input.files[0]));
    ['dragenter','dragover'].forEach(name => dropzone.addEventListener(name, event => {
      event.preventDefault(); dropzone.classList.add('dragover');
    }));
    ['dragleave','drop'].forEach(name => dropzone.addEventListener(name, event => {
      event.preventDefault(); dropzone.classList.remove('dragover');
    }));
    dropzone.addEventListener('drop', event => {
      const file = event.dataTransfer.files[0]; if (!file) return;
      try { input.files = event.dataTransfer.files; } catch (_) {}
      selectFile(file);
    });
    form.addEventListener('submit', event => {
      event.preventDefault(); const file = selectedFile;
      if (!file || !/\.bin$/i.test(file.name)) return;
      const data = new FormData(); data.append('update', file, file.name);
      const xhr = new XMLHttpRequest();
      uploadBtn.disabled = true; progressWrap.classList.add('show');
      progressFill.style.width = '0%'; progressPct.textContent = '0%';
      progressLabel.textContent = 'UPLOADING'; setStatus('Jangan tutup halaman selama proses berlangsung.');
      xhr.upload.addEventListener('progress', event => {
        if (!event.lengthComputable) return;
        const percent = Math.min(100, Math.round(event.loaded / event.total * 100));
        progressFill.style.width = percent + '%'; progressPct.textContent = percent + '%';
        if (percent >= 100) { progressLabel.textContent = 'INSTALLING'; setStatus('Memasang firmware ke perangkat.'); }
      });
      xhr.addEventListener('load', () => {
        if (xhr.status === 200 && /^OK\b/i.test((xhr.responseText || '').trim())) {
          progressFill.style.width = '100%'; progressPct.textContent = '100%';
          progressLabel.textContent = 'COMPLETE'; setStatus('Berhasil. Perangkat akan memulai ulang.', 'ok');
        } else {
          setStatus('Gagal: ' + ((xhr.responseText || 'respons tidak valid').trim()), 'err'); uploadBtn.disabled = false;
        }
      });
      xhr.addEventListener('error', () => { setStatus('Koneksi terputus. Periksa Wi-Fi.', 'err'); uploadBtn.disabled = false; });
      xhr.addEventListener('timeout', () => { setStatus('Waktu koneksi habis. Coba kembali.', 'err'); uploadBtn.disabled = false; });
      xhr.open('POST', '/update', true); xhr.timeout = 180000; xhr.send(data);
    });
  </script>
</body>
</html>
)rawliteral";

// ============================================================
// I2S AUDIO MODULE (MAX98357A)
// ============================================================
void setupAudioI2S() {
  i2s_config_t cfg = {};
  cfg.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX);
  cfg.sample_rate = SAMPLE_RATE;
  cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  cfg.channel_format = I2S_CHANNEL_FMT_ONLY_LEFT;
  cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  cfg.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
  cfg.dma_buf_count = 6;
  cfg.dma_buf_len = 256;
  cfg.use_apll = false;
  cfg.tx_desc_auto_clear = true;

  i2s_pin_config_t pins = {};
  pins.bck_io_num = I2S_BCLK;
  pins.ws_io_num = I2S_LRC;
  pins.data_out_io_num = I2S_DIN;
  pins.data_in_io_num = I2S_PIN_NO_CHANGE;

  i2s_driver_install(I2S_PORT, &cfg, 0, nullptr);
  i2s_set_pin(I2S_PORT, &pins);
  i2s_zero_dma_buffer(I2S_PORT);
}

void writeToneSamples(int freqHz, int durationMs, float amplitude) {
  const int totalSamples = (SAMPLE_RATE * durationMs) / 1000;
  constexpr int chunkSize = 128;
  int16_t buf[chunkSize];
  float phase = 0.0f;
  const float step = (2.0f * PI * freqHz) / SAMPLE_RATE;

  int sent = 0;
  while (sent < totalSamples) {
    const int n = min(chunkSize, totalSamples - sent);
    for (int i = 0; i < n; ++i) {
      const float env = sinf(PI * (float)(sent + i) / (float)max(1, totalSamples));
      buf[i] = (int16_t)(sinf(phase) * amplitude * env);
      phase += step;
      if (phase >= 2.0f * PI) phase -= 2.0f * PI;
    }
    size_t written = 0;
    i2s_write(I2S_PORT, buf, n * sizeof(int16_t), &written, portMAX_DELAY);
    sent += n;
  }
}

void drawAudioMeterBar(int levelPct, uint16_t barColor, const char* rightLabel) {
  tft.fillRect(8, 114, 112, 11, COL_BG);
  const int clamped = constrain(levelPct, 0, 100);
  const int barW = (76 * clamped) / 100;
  tft.drawRect(8, 116, 78, 7, COL_GOLD_DIM);
  if (barW > 1) {
    tft.fillRect(9, 117, barW, 5, barColor);
  }
  tft.setTextWrap(false);
  tft.setTextSize(1);
  tft.setTextColor(barColor);
  tft.setCursor(90, 116);
  tft.print(rightLabel);
}

void playSecondTickAndShow(int secVal) {
  if (serviceScreenActive) return;

  char secTag[8];
  snprintf(secTag, sizeof(secTag), "S:%02d", secVal);
  drawAudioMeterBar(35, COL_GREEN, secTag);
  writeToneSamples(1200, 22, 2200.0f);
  i2s_zero_dma_buffer(I2S_PORT);
  drawAudioMeterBar(0, COL_MUTED, secTag);
}

void playMinuteAlarmAndShow(int hour24, int minuteVal) {
  if (serviceScreenActive) return;

  snprintf(alarmLabel, sizeof(alarmLabel), "ALARM %02d:%02d", hour24, minuteVal);
  alarmBannerActive = true;
  alarmBannerUntilMs = millis() + 2500UL;

  tft.fillRect(0, 125, SCREEN_W, SCREEN_H - 125, COL_BG);
  tft.setTextWrap(false);
  tft.setTextSize(1);
  tft.setTextColor(COL_CORAL);
  tft.setCursor(16, 130);
  tft.print(alarmLabel);

  const int freqs[] = {1046, 1318, 1568};
  for (int i = 0; i < 3; ++i) {
    server.handleClient();
    drawAudioMeterBar(95, COL_CORAL, "ALRM");
    writeToneSamples(freqs[i], 110, 6500.0f);
    i2s_zero_dma_buffer(I2S_PORT);
    drawAudioMeterBar(20, COL_CORAL, "ALRM");
    delay(45);
  }
  drawAudioMeterBar(0, COL_GOLD, "ALRM");
}

// ============================================================
// DISPLAY MODULE
// ============================================================
void drawStaticScene() {
  faceCanvas.fillScreen(COL_BG);
  faceCanvas.setTextWrap(false);

  faceCanvas.setTextSize(1);
  faceCanvas.setTextColor(COL_GOLD);
  faceCanvas.setCursor(8, 6);
  faceCanvas.print(DEVICE_NAME);
  faceCanvas.drawFastHLine(7, 18, SCREEN_W - 14, COL_GOLD_DIM);

  faceCanvas.fillCircle(CLK_CX, CLK_CY, CLK_R + 1, COL_GOLD_DIM);
  faceCanvas.fillCircle(CLK_CX, CLK_CY, CLK_R, COL_FACE);
  faceCanvas.drawCircle(CLK_CX, CLK_CY, CLK_R - 1, COL_GOLD);
  faceCanvas.drawCircle(CLK_CX, CLK_CY, CLK_R - 3, COL_FACE_HI);
  faceCanvas.drawCircle(CLK_CX, CLK_CY, 22, COL_GOLD_DIM);

  for (int i = 0; i < 60; ++i) {
    const float rad = (i * 6.0f - 90.0f) * (PI / 180.0f);
    const bool major = (i % 5 == 0);
    const int outerR = CLK_R - 4;
    const int innerR = major ? (CLK_R - 10) : (CLK_R - 7);
    const int x1 = CLK_CX + (int)lroundf(cosf(rad) * innerR);
    const int y1 = CLK_CY + (int)lroundf(sinf(rad) * innerR);
    const int x2 = CLK_CX + (int)lroundf(cosf(rad) * outerR);
    const int y2 = CLK_CY + (int)lroundf(sinf(rad) * outerR);
    faceCanvas.drawLine(x1, y1, x2, y2, major ? COL_GOLD : COL_TICK);
  }

  faceCanvas.setTextSize(1);
  faceCanvas.setTextColor(COL_GOLD);
  faceCanvas.setCursor(58, 39); faceCanvas.print("12");
  faceCanvas.setCursor(88, 65); faceCanvas.print("3");
  faceCanvas.setCursor(61, 91); faceCanvas.print("6");
  faceCanvas.setCursor(35, 65); faceCanvas.print("9");

  faceCanvas.drawFastHLine(18, 126, SCREEN_W - 36, COL_GOLD_DIM);
}

void presentStaticScene() {
  tft.drawRGBBitmap(0, 0, faceCanvas.getBuffer(), SCREEN_W, SCREEN_H);
}

void drawNetworkStatus() {
  tft.fillRect(91, 3, 34, 13, COL_BG);
  const bool connected = WiFi.status() == WL_CONNECTED;
  tft.fillCircle(95, 9, 2, connected ? COL_GREEN : COL_MUTED);
  tft.setTextWrap(false);
  tft.setTextSize(1);
  tft.setTextColor(connected ? COL_GREEN : COL_MUTED);
  tft.setCursor(101, 6);
  tft.print(connected ? "NET" : "OFF");
}

void plotHand(float angleDeg, int length, uint16_t color, uint8_t thickness, bool restore) {
  const float rad = (angleDeg - 90.0f) * (PI / 180.0f);
  const int xEnd = CLK_CX + (int)lroundf(cosf(rad) * length);
  const int yEnd = CLK_CY + (int)lroundf(sinf(rad) * length);

  const float perp = rad + (PI / 2.0f);
  const int ox = (int)lroundf(cosf(perp));
  const int oy = (int)lroundf(sinf(perp));
  const int halfWidth = (thickness - 1) / 2;

  int x = CLK_CX;
  int y = CLK_CY;
  const int dx = abs(xEnd - x);
  const int sx = (x < xEnd) ? 1 : -1;
  const int dy = -abs(yEnd - y);
  const int sy = (y < yEnd) ? 1 : -1;
  int err = dx + dy;

  while (true) {
    for (int offset = -halfWidth; offset <= halfWidth; ++offset) {
      const int px = x + ox * offset;
      const int py = y + oy * offset;
      if (px < 0 || px >= SCREEN_W || py < 0 || py >= SCREEN_H) continue;
      if (py < 113) {
        if (restore) tft.drawPixel(px, py, faceCanvas.getPixel(px, py));
        else tft.drawPixel(px, py, color);
      }
    }
    if (x == xEnd && y == yEnd) break;
    const int twiceErr = 2 * err;
    if (twiceErr >= dy) { err += dy; x += sx; }
    if (twiceErr <= dx) { err += dx; y += sy; }
  }
}

void drawHandHub() {
  tft.fillCircle(CLK_CX, CLK_CY, 4, COL_GOLD_DIM);
  tft.fillCircle(CLK_CX, CLK_CY, 2, COL_IVORY);
  tft.drawPixel(CLK_CX, CLK_CY, COL_CORAL);
}

void renderHands(int hour24, int minute, int second) {
  const float hourAngle = ((hour24 % 12) + minute / 60.0f + second / 3600.0f) * 30.0f;
  const float minuteAngle = (minute + second / 60.0f) * 6.0f;
  const float secondAngle = second * 6.0f;

  if (handsDrawn) {
    plotHand(prevHourAngle,   CLK_R - 20, COL_GOLD,  3, true);
    plotHand(prevMinuteAngle, CLK_R - 12, COL_IVORY, 3, true);
    plotHand(prevSecondAngle, CLK_R - 6,  COL_CORAL, 1, true);
  }

  plotHand(hourAngle,   CLK_R - 20, COL_GOLD,  3, false);
  plotHand(minuteAngle, CLK_R - 12, COL_IVORY, 3, false);
  plotHand(secondAngle, CLK_R - 6,  COL_CORAL, 1, false);
  drawHandHub();

  prevHourAngle = hourAngle;
  prevMinuteAngle = minuteAngle;
  prevSecondAngle = secondAngle;
  handsDrawn = true;
}

const char* dayNameShort(int day) {
  static const char* names[] = {"MIN", "SEN", "SEL", "RAB", "KAM", "JUM", "SAB"};
  return names[(day >= 0 && day <= 6) ? day : 0];
}

const char* monthNameShort(int month) {
  static const char* names[] = {"JAN", "FEB", "MAR", "APR", "MEI", "JUN", "JUL", "AGU", "SEP", "OKT", "NOV", "DES"};
  return names[(month >= 0 && month <= 11) ? month : 0];
}

void renderFooter(const struct tm& t, bool forceRedraw) {
  if (alarmBannerActive) return;

  const bool timeChanged = forceRedraw || t.tm_hour != prevHour24 || t.tm_min != prevMin;
  const bool dateChanged = forceRedraw || t.tm_mday != prevDay ||
                           t.tm_mon != prevMonth || (t.tm_year + 1900) != prevYear;

  if (timeChanged) {
    tft.fillRect(24, 128, 82, 17, COL_BG);
    char timeText[6];
    snprintf(timeText, sizeof(timeText), "%02d:%02d", t.tm_hour, t.tm_min);
    tft.setTextSize(2);
    tft.setTextColor(COL_IVORY);
    tft.setCursor(31, 129);
    tft.print(timeText);

    tft.setTextSize(1);
    tft.setTextColor(COL_GOLD);
    tft.setCursor(94, 134);
    tft.print("WIB");
  }

  if (dateChanged) {
    tft.fillRect(7, 148, 114, 11, COL_BG);
    char dateText[24];
    snprintf(dateText, sizeof(dateText), "%s %02d %s %04d",
             dayNameShort(t.tm_wday), t.tm_mday,
             monthNameShort(t.tm_mon), t.tm_year + 1900);
    tft.setTextSize(1);
    tft.setTextColor(COL_MUTED);
    tft.setCursor(8, 149);
    tft.print(dateText);
  }
}

void renderWaitingFooter() {
  if (alarmBannerActive) return;
  tft.fillRect(15, 128, 98, 30, COL_BG);
  tft.setTextSize(2);
  tft.setTextColor(COL_IVORY);
  tft.setCursor(32, 129);
  tft.print("--:--");
  tft.setTextSize(1);
  tft.setTextColor(COL_GOLD);
  tft.setCursor(94, 134);
  tft.print("WIB");
  tft.setTextColor(COL_MUTED);
  tft.setCursor(31, 149);
  tft.print("WAITING FOR NTP");
}

void restoreMainDisplay() {
  serviceScreenActive = false;
  alarmBannerActive = false;
  drawStaticScene();
  presentStaticScene();
  drawNetworkStatus();
  drawAudioMeterBar(0, COL_MUTED, "S:--");
  handsDrawn = false;

  struct tm timeinfo;
  if (getLocalTime(&timeinfo, 100) && timeinfo.tm_year >= (2024 - 1900)) {
    renderHands(timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec);
    renderFooter(timeinfo, true);
    prevHour24 = timeinfo.tm_hour;
    prevMin = timeinfo.tm_min;
    prevSec = timeinfo.tm_sec;
    prevDay = timeinfo.tm_mday;
    prevMonth = timeinfo.tm_mon;
    prevYear = timeinfo.tm_year + 1900;
  } else {
    renderWaitingFooter();
  }
}

// ============================================================
// SERVICE DISPLAY (OTA)
// ============================================================
void drawServiceScreen(const char* title, const char* subtitle, int percent, bool success = false) {
  serviceScreenActive = true;
  tft.fillScreen(COL_BG);
  tft.setTextWrap(false);
  tft.setTextSize(1);
  tft.setTextColor(COL_GOLD);
  tft.setCursor(9, 10);
  tft.print(DEVICE_NAME);
  tft.drawFastHLine(8, 23, SCREEN_W - 16, COL_GOLD_DIM);

  tft.setTextColor(success ? COL_GREEN : COL_IVORY);
  tft.setCursor(12, 44);
  tft.print(title);
  tft.setTextColor(COL_MUTED);
  tft.setCursor(12, 59);
  tft.print(subtitle);

  tft.setTextSize(2);
  tft.setTextColor(success ? COL_GREEN : COL_GOLD);
  tft.setCursor(percent >= 0 ? 44 : 49, 84);
  if (percent >= 0) {
    char value[8];
    snprintf(value, sizeof(value), "%d%%", constrain(percent, 0, 100));
    tft.print(value);
  } else {
    tft.print("OTA");
  }

  tft.drawRoundRect(10, 113, 108, 10, 3, COL_GOLD_DIM);
  const int fillWidth = (percent < 0) ? 68 : constrain((104 * percent) / 100, 0, 104);
  if (fillWidth > 0) {
    tft.fillRoundRect(12, 115, fillWidth, 6, 2, success ? COL_GREEN : COL_GOLD);
  }

  tft.setTextSize(1);
  tft.setTextColor(COL_MUTED);
  tft.setCursor(15, 141);
  tft.print(success ? "RESTARTING DEVICE..." : "KEEP POWER CONNECTED");
}

// ============================================================
// NETWORK & TIME SERVICES
// ============================================================
void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.persistent(false);
  WiFi.setSleep(false);
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  const unsigned long started = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - started < 15000) {
    delay(250);
  }
}

void syncNTPTime() {
  if (WiFi.status() != WL_CONNECTED) return;

  lastNtpAttemptMs = millis();
  configTime(GMT_OFFSET_SEC, DAYLIGHT_OFFSET_SEC,
             "pool.ntp.org", "time.google.com", "time.nist.gov");

  struct tm timeinfo;
  const unsigned long started = millis();
  while (!getLocalTime(&timeinfo, 250) && millis() - started < 8000) {
    delay(150);
  }

  if (getLocalTime(&timeinfo, 250) && timeinfo.tm_year >= (2024 - 1900)) {
    timeSynced = true;
  }
}

// ============================================================
// WEB SERVICE / OTA
// ============================================================
bool requireOtaAuth() {
  if (server.authenticate(OTA_USER, OTA_PASS)) return true;
  server.requestAuthentication();
  return false;
}

void resetOtaState() {
  if (Update.isRunning()) Update.abort();
  otaUploadStarted = false;
  otaUploadFinished = false;
  otaUploadFailed = false;
}

void setupWebConsole() {
  server.on("/", HTTP_GET, []() {
    if (!requireOtaAuth()) return;
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "text/html; charset=utf-8", consoleHtml);
  });

  server.on("/update", HTTP_POST, []() {
    if (!requireOtaAuth()) return;

    const bool success = otaUploadFinished && !otaUploadFailed && !Update.hasError();
    server.sendHeader("Connection", "close");
    server.send(success ? 200 : 500,
                "text/plain",
                success ? "OK" : "FAIL: firmware installation failed");

    if (success) {
      drawServiceScreen("UPDATE COMPLETE", "Firmware installed", 100, true);
      delay(600);
      ESP.restart();
    } else {
      drawServiceScreen("UPDATE FAILED", "Try uploading .ino.bin again", 0, false);
      resetOtaState();
      delay(1500);
      restoreMainDisplay();
    }
  }, []() {
    HTTPUpload& upload = server.upload();

    if (upload.status == UPLOAD_FILE_START) {
      if (!server.authenticate(OTA_USER, OTA_PASS)) {
        otaAuthPassed = false;
        otaUploadFailed = true;
        return;
      }
      otaAuthPassed = true;
      resetOtaState();

      String filename = upload.filename;
      filename.toLowerCase();
      if (!filename.endsWith(".bin")) {
        otaUploadFailed = true;
        drawServiceScreen("INVALID FILE", "Select a .bin firmware file", 0, false);
        return;
      }

      const size_t updateSize = (upload.totalSize > 0) ? upload.totalSize : UPDATE_SIZE_UNKNOWN;
      drawServiceScreen("UPLOADING OTA", "Writing to flash partition...", -1, false);

      if (Update.begin(updateSize, U_FLASH)) {
        otaUploadStarted = true;
      } else {
        otaUploadFailed = true;
        drawServiceScreen("BEGIN FAILED", "Partition open error", 0, false);
      }
    }
    else if (upload.status == UPLOAD_FILE_WRITE) {
      if (!otaAuthPassed || !otaUploadStarted || otaUploadFailed) return;
      const size_t written = Update.write(upload.buf, upload.currentSize);
      if (written != upload.currentSize) {
        otaUploadFailed = true;
        Update.abort();
        drawServiceScreen("WRITE FAILED", "Flash write error", 0, false);
      }
    }
    else if (upload.status == UPLOAD_FILE_END) {
      if (!otaAuthPassed) return;
      if (otaUploadStarted && !otaUploadFailed && Update.end(true)) {
        otaUploadFinished = true;
        drawServiceScreen("VERIFYING", "Firmware image valid", 100, true);
      } else {
        otaUploadFailed = true;
        otaUploadFinished = false;
        if (Update.isRunning()) Update.abort();
        drawServiceScreen("VERIFY FAILED", "Invalid or incomplete .bin", 0, false);
      }
    }
    else if (upload.status == UPLOAD_FILE_ABORTED) {
      otaUploadFailed = true;
      otaUploadFinished = false;
      if (Update.isRunning()) Update.abort();
      otaUploadStarted = false;
      drawServiceScreen("UPLOAD ABORTED", "No firmware installed", 0, false);
    }
  });

  server.begin();
}

// ============================================================
// ARDUINO ENTRY POINTS
// ============================================================
void setup() {
  Serial.begin(115200);

  tft.initR(INITR_BLACKTAB);
  tft.setRotation(0);
  tft.fillScreen(COL_BG);
  tft.setTextWrap(false);

  setupAudioI2S();
  connectWiFi();
  setupWebConsole();
  if (WiFi.status() == WL_CONNECTED) syncNTPTime();

  restoreMainDisplay();
  lastWifiConnected = (WiFi.status() == WL_CONNECTED);
}

void loop() {
  server.handleClient();

  if (serviceScreenActive) {
    delay(10);
    return;
  }

  const unsigned long now = millis();

  if (alarmBannerActive && now >= alarmBannerUntilMs) {
    alarmBannerActive = false;
    tft.fillRect(0, 128, SCREEN_W, SCREEN_H - 128, COL_BG);
    prevHour24 = -1;
    prevMin = -1;
    prevDay = -1;
  }

  const bool wifiConnected = (WiFi.status() == WL_CONNECTED);
  if (wifiConnected != lastWifiConnected) {
    lastWifiConnected = wifiConnected;
    drawNetworkStatus();
  }

  if (wifiConnected && !timeSynced && now - lastNtpAttemptMs > 60000UL) {
    syncNTPTime();
  }

  if (now - lastTickMs >= 1000UL) {
    lastTickMs = now;

    struct tm timeinfo;
    if (getLocalTime(&timeinfo, 50) && timeinfo.tm_year >= (2024 - 1900)) {
      const bool secondChanged = timeinfo.tm_sec != prevSec;
      const bool minuteChanged = timeinfo.tm_min != prevMin;
      const bool hourChanged = timeinfo.tm_hour != prevHour24;

      if (secondChanged || minuteChanged || hourChanged || !handsDrawn) {
        renderHands(timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec);
        renderFooter(timeinfo, false);

        if (minuteChanged && prevMin != -1 && timeinfo.tm_sec == 0) {
          playMinuteAlarmAndShow(timeinfo.tm_hour, timeinfo.tm_min);
        } else if (secondChanged) {
          playSecondTickAndShow(timeinfo.tm_sec);
        }

        prevHour24 = timeinfo.tm_hour;
        prevMin = timeinfo.tm_min;
        prevSec = timeinfo.tm_sec;
        prevDay = timeinfo.tm_mday;
        prevMonth = timeinfo.tm_mon;
        prevYear = timeinfo.tm_year + 1900;
      }
      timeSynced = true;
    }
  }

  delay(20);
}
