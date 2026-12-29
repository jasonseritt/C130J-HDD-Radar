// Alert sounds - see snd.h.
//
// ES8311 codec on the shared I2C bus (0x18), fed by I2S0: MCLK 12, BCLK 13, LRCK 15,
// DOUT 16 (Waveshare ESP32-S3-Touch-LCD-3.5). The NS4150B speaker amplifier's enable is
// pulled on in hardware. The codec set-up follows Espressif's es8311 driver (Apache-2.0)
// for one fixed clock: 16 kHz, 16-bit, MCLK = 256 x fs from the MCLK pin, codec as slave.
//
// The sounds are synthesized in the background at start-up (see the tables below), or
// taken from recordings if tools/make_sounds.py has produced snd_data.h.
#include "snd.h"
#if SND_FEATURES
#include <Wire.h>
#include <driver/i2s.h>
#if __has_include("snd_data.h")
#include "snd_data.h"          // recorded sounds, 16 kHz mono int16
#define SND_RECORDED 1
#endif

static const int    RATE   = 16000;
static const uint8_t ADDR  = 0x18;
static const i2s_port_t PORT = I2S_NUM_0;

static bool          s_ok = false;
static QueueHandle_t s_q;
static int16_t*      s_pcm[2];
static size_t        s_len[2];

// ---------- codec ----------
static bool wr(uint8_t reg, uint8_t v) {
  Wire.beginTransmission(ADDR); Wire.write(reg); Wire.write(v);
  return Wire.endTransmission() == 0;
}
static int rd(uint8_t reg) {
  Wire.beginTransmission(ADDR); Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return -1;
  if (Wire.requestFrom((int)ADDR, 1) != 1) return -1;
  return Wire.read();
}

static bool codecInit() {
  if (!wr(0x00, 0x1F)) return false;            // reset
  delay(20);
  wr(0x00, 0x00);
  wr(0x00, 0x80);                               // power on
  wr(0x01, 0x3F);                               // all clocks on, MCLK from the MCLK pin
  int r06 = rd(0x06); if (r06 < 0) return false;
  wr(0x06, (r06 & 0xE0) | 0x03);                // SCLK not inverted, BCLK divider 4 (64 x fs)
  int r02 = rd(0x02); wr(0x02, r02 & 0x07);     // pre-divider 1, multiplier 1x  (4.096 MHz / 16 kHz)
  wr(0x03, 0x10);                               // single speed, ADC OSR
  wr(0x04, 0x10);                               // DAC OSR
  wr(0x05, 0x00);                               // ADC / DAC clock dividers 1
  int r07 = rd(0x07); wr(0x07, r07 & 0xC0);     // LRCK divider 256
  wr(0x08, 0xFF);
  int r00 = rd(0x00); wr(0x00, r00 & 0xBF);     // slave serial port
  wr(0x09, 0x0C);                               // SDP in: I2S, 16-bit
  wr(0x0A, 0x0C);                               // SDP out: I2S, 16-bit
  wr(0x0D, 0x01);                               // analog power up
  wr(0x0E, 0x02);
  wr(0x12, 0x00);                               // DAC on
  wr(0x13, 0x10);                               // output driver on
  wr(0x1C, 0x6A);
  wr(0x37, 0x08);                               // DAC equalizer bypass
  wr(0x32, (SND_VOLUME * 256 / 100) - 1);       // DAC volume
  return true;
}

static bool i2sInit() {
  i2s_config_t c = {};
  c.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX);
  c.sample_rate = RATE;
  c.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  c.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
  c.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  c.dma_buf_count = 6;
  c.dma_buf_len = 256;
  c.tx_desc_auto_clear = true;                  // silence between sounds
  c.mclk_multiple = I2S_MCLK_MULTIPLE_256;
  if (i2s_driver_install(PORT, &c, 0, nullptr) != ESP_OK) return false;
  i2s_pin_config_t p = {};
  p.mck_io_num = 12; p.bck_io_num = 13; p.ws_io_num = 15; p.data_out_num = 16; p.data_in_num = I2S_PIN_NO_CHANGE;
  return i2s_set_pin(PORT, &p) == ESP_OK;
}

// ---------- sounds ----------
static int16_t* alloc(size_t n) {
  int16_t* b = (int16_t*)ps_malloc(n * 2);
  if (!b) b = (int16_t*)malloc(n * 2);
  return b;
}

#ifndef SND_RECORDED
// Double ding (new watch / advisory / statement) and three-burst klaxon (new warning),
// rebuilt from the measured frequencies and timing of the C-130J ACAWS-style tones in the
// Anubis DCS Hercules mod: each is a sum of its strongest partials under its measured
// loudness curve (tools/make_sounds.py can replace them with recordings instead).
static const float DING_PARTS[][2] = {   // Hz, relative level
  {   761.1f, 0.040f },
  {   772.2f, 0.086f },
  {   789.3f, 1.000f },
  {   799.4f, 0.147f },
  {   817.3f, 0.027f },
  {  3108.5f, 0.058f },
  {  3121.6f, 0.065f },
  {  3139.5f, 0.070f },
  {  3147.5f, 0.158f },
  {  3156.3f, 0.832f },
  {  3168.4f, 0.160f },
  {  3183.5f, 0.056f },
  {  3202.4f, 0.044f },
  {  3227.0f, 0.032f } };
static const float DING_ENV[] = {   // loudness every 5 ms, both strikes
  0.007f, 0.018f, 0.037f, 0.035f, 0.047f, 0.434f, 0.615f, 0.728f, 0.722f, 0.775f, 0.714f, 0.538f,
  0.537f, 0.482f, 0.409f, 0.360f, 0.263f, 0.252f, 0.220f, 0.213f, 0.198f, 0.194f, 0.198f, 0.215f,
  0.257f, 0.258f, 0.214f, 0.169f, 0.143f, 0.133f, 0.125f, 0.103f, 0.097f, 0.098f, 0.102f, 0.101f,
  0.087f, 0.075f, 0.074f, 0.069f, 0.065f, 0.078f, 0.103f, 0.110f, 0.116f, 0.123f, 0.138f, 0.140f,
  0.137f, 0.141f, 0.133f, 0.115f, 0.104f, 0.097f, 0.087f, 0.080f, 0.078f, 0.075f, 0.078f, 0.077f,
  0.080f, 0.082f, 0.081f, 0.078f, 0.077f, 0.081f, 0.108f, 0.113f, 0.086f, 0.101f, 0.107f, 0.106f,
  0.080f, 0.062f, 0.072f, 0.091f, 0.629f, 0.774f, 0.731f, 0.899f, 0.964f, 1.000f, 0.930f, 0.790f,
  0.696f, 0.595f, 0.519f, 0.441f, 0.401f, 0.375f, 0.372f, 0.377f, 0.368f, 0.336f, 0.299f, 0.277f,
  0.239f, 0.197f, 0.178f, 0.156f, 0.140f, 0.130f, 0.113f, 0.113f, 0.095f, 0.092f, 0.087f, 0.089f,
  0.077f, 0.067f, 0.064f, 0.069f, 0.082f, 0.096f, 0.101f, 0.106f, 0.108f, 0.113f, 0.111f, 0.107f,
  0.111f, 0.105f, 0.100f, 0.096f, 0.088f, 0.088f, 0.094f, 0.075f, 0.068f, 0.068f, 0.082f, 0.072f,
  0.060f, 0.066f, 0.065f, 0.065f, 0.066f, 0.072f, 0.073f, 0.071f, 0.078f, 0.081f, 0.075f, 0.064f,
  0.054f, 0.044f, 0.033f, 0.022f, 0.014f, 0.007f, 0.003f, 0.007f, 0.008f, 0.006f, 0.003f, 0.002f,
  0.001f, 0.001f, 0.001f, 0.001f, 0.001f, 0.000f, 0.000f, 0.000f, 0.000f };
static const float KLAX_PARTS[][2] = {   // Hz, relative level
  {   381.5f, 0.034f },
  {   397.7f, 0.267f },
  {   413.2f, 0.052f },
  {   645.0f, 0.526f },
  {   662.5f, 0.127f },
  {   750.6f, 0.049f },
  {   794.4f, 1.000f },
  {   811.9f, 0.130f },
  {   825.3f, 0.060f },
  {   844.5f, 0.052f },
  {   892.6f, 0.031f },
  {  1046.7f, 0.059f },
  {  1092.5f, 0.390f },
  {  1110.3f, 0.034f },
  {  1139.9f, 0.050f },
  {  1191.4f, 0.051f },
  {  1424.9f, 0.038f },
  {  1489.5f, 0.070f },
  {  1540.3f, 0.102f },
  {  1589.1f, 0.820f },
  {  1607.9f, 0.059f },
  {  1638.2f, 0.130f },
  {  1687.0f, 0.031f },
  {  2135.5f, 0.032f },
  {  2185.6f, 0.171f },
  {  2234.1f, 0.043f },
  {  3079.9f, 0.054f },
  {  3130.4f, 0.049f },
  {  3179.2f, 0.233f },
  {  3228.6f, 0.072f },
  {  3279.4f, 0.027f },
  {  3328.2f, 0.031f } };
static const float KLAX_BURSTS[][2] = { { 0.000f, 0.150f }, { 0.214f, 0.146f }, { 0.424f, 0.142f } };   // start, length (s)

// Sum of partials into a float buffer, then normalized into int16.
// Each partial is a rotating phasor (a few multiplies per sample instead of sinf), and the
// task sleeps a tick every 1000 samples: the core 0 task watchdog resets the board if its
// idle task is starved for 5 s, which a sinf() loop here did in 1.2.6.
static int16_t* additive(const float (*parts)[2], int np, size_t n, float (*env)(float)) {
  float* f = (float*)ps_malloc(n * sizeof(float));
  int16_t* b = alloc(n);
  float re[40], im[40], cr[40], ci[40];
  if (!f || !b || np > 40) { free(f); free(b); return nullptr; }
  for (int k = 0; k < np; k++) {
    float w = 2 * PI * parts[k][0] / RATE, ph = k * 1.7f;
    cr[k] = cosf(w); ci[k] = sinf(w);
    re[k] = cosf(ph); im[k] = sinf(ph);                       // im = sin(phase) is the output
  }
  float peak = 1e-6f;
  for (size_t i = 0; i < n; i++) {
    float v = 0;
    for (int k = 0; k < np; k++) {
      v += parts[k][1] * im[k];
      float r = re[k] * cr[k] - im[k] * ci[k];
      im[k] = re[k] * ci[k] + im[k] * cr[k];
      re[k] = r;
    }
    if ((i & 1023) == 1023) {                                 // keep the phasors on the unit circle
      for (int k = 0; k < np; k++) { float g = 1.0f / sqrtf(re[k] * re[k] + im[k] * im[k]); re[k] *= g; im[k] *= g; }
      vTaskDelay(1);                                          // let the idle task (watchdog) run
    }
    v *= env((float)i / RATE);
    f[i] = v;
    if (fabsf(v) > peak) peak = fabsf(v);
  }
  float g = 0.9f * 32767 / peak;
  for (size_t i = 0; i < n; i++) b[i] = (int16_t)lroundf(f[i] * g);
  free(f);
  return b;
}

static float dingEnv(float t) {
  const int n = sizeof DING_ENV / sizeof DING_ENV[0];
  float p = t / 0.005f - 0.5f;
  if (p <= 0) return DING_ENV[0];
  int i = (int)p;
  if (i >= n - 1) return DING_ENV[n - 1];
  float u = p - i;
  return DING_ENV[i] + (DING_ENV[i + 1] - DING_ENV[i]) * u;
}

static float klaxEnv(float t) {
  for (auto& b : KLAX_BURSTS) {
    float tb = t - b[0];
    if (tb >= 0 && tb < b[1]) return fminf(1.0f, tb / 0.012f) * fminf(1.0f, (b[1] - tb) / 0.006f);
  }
  return 0;
}

static void makeDing() {
  size_t n = (size_t)(sizeof DING_ENV / sizeof DING_ENV[0]) * RATE / 200;     // 5 ms per entry
  s_pcm[SND_DING] = additive(DING_PARTS, sizeof DING_PARTS / sizeof DING_PARTS[0], n, dingEnv);
  s_len[SND_DING] = s_pcm[SND_DING] ? n : 0;
}

static void makeKlaxon() {
  size_t n = (size_t)(0.59f * RATE);
  s_pcm[SND_KLAXON] = additive(KLAX_PARTS, sizeof KLAX_PARTS / sizeof KLAX_PARTS[0], n, klaxEnv);
  s_len[SND_KLAXON] = s_pcm[SND_KLAXON] ? n : 0;
}
#endif

static int16_t s_frame[512];                                 // 256 stereo samples (off the stack)

static void task(void*) {
  int16_t* frame = s_frame;
#ifndef SND_RECORDED
  uint32_t t0 = millis();
  makeDing();
  makeKlaxon();
  Serial.printf("[snd] sounds built in %lu ms\n", (unsigned long)(millis() - t0));
#endif
  for (;;) {
    int id;
    if (xQueueReceive(s_q, &id, portMAX_DELAY) != pdTRUE) continue;
    const int16_t* src = s_pcm[id]; size_t n = s_len[id];
    if (!src) continue;
    Serial.printf("[snd] playing %s\n", id == SND_KLAXON ? "warning" : "alert");
    for (size_t i = 0; i < n; i += 256) {
      size_t k = min((size_t)256, n - i), w;
      for (size_t j = 0; j < k; j++) frame[2 * j] = frame[2 * j + 1] = src[i + j];
      i2s_write(PORT, frame, k * 4, &w, portMAX_DELAY);
    }
  }
}

void sndBegin() {
  if (!codecInit()) { Serial.println("[snd] ES8311 codec not answering - sound off"); return; }
  if (!i2sInit())   { Serial.println("[snd] I2S start failed - sound off"); return; }
#ifdef SND_RECORDED
  s_pcm[SND_DING] = (int16_t*)SND_DING_PCM;     s_len[SND_DING] = SND_DING_LEN;
  s_pcm[SND_KLAXON] = (int16_t*)SND_KLAXON_PCM; s_len[SND_KLAXON] = SND_KLAXON_LEN;
#endif
  s_q = xQueueCreate(4, sizeof(int));
  xTaskCreatePinnedToCore(task, "snd", 8192, nullptr, 1, nullptr, 0);
  s_ok = true;
  Serial.println("[snd] ready");
}

bool sndOk() { return s_ok; }

void sndPlay(SndId id, bool force) {
  bool on = id == SND_KLAXON ? g_set.sndWarn : g_set.sndChime;
  if (!s_ok || (!on && !force)) return;
  int v = id;
  xQueueSend(s_q, &v, 0);
}

#endif
