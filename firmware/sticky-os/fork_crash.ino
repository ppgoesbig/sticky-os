// Fork: the last crash, from the core dump the panic handler writes to flash
// (the "coredump" partition, partitions.csv). It's in the log at every start
// and on About, so a crash away from a computer (on battery: no USB log) can
// still be traced. The addresses decode against the release's ELF:
//   xtensa-esp32s3-elf-addr2line -pfiaC -e sticky-os.ino.elf 0x42...
// A brownout or a power cut leaves no core dump: About's reset reason says those.

#include <esp_core_dump.h>

// crashLine (About's row) is declared in sticky-os.ino.

static void crashReport() {
  if (esp_core_dump_image_check() != ESP_OK) return;
  esp_core_dump_summary_t *s = (esp_core_dump_summary_t *)calloc(1, sizeof(esp_core_dump_summary_t));
  if (!s) return;
  if (esp_core_dump_get_summary(s) == ESP_OK) {
    char hex[16];
    String bt;
    uint32_t depth = min<uint32_t>(s->exc_bt_info.depth, 16);
    for (uint32_t i = 0; i < depth; i++) {
      snprintf(hex, sizeof hex, " 0x%08lx", (unsigned long)s->exc_bt_info.bt[i]);
      bt += hex;
    }
    s->exc_task[sizeof s->exc_task - 1] = 0;
    Serial.printf("crash: the last one was in task %s at 0x%08lx, cause %lu, address 0x%08lx, firmware %.16s; backtrace%s%s\n",
                  s->exc_task, (unsigned long)s->exc_pc, (unsigned long)s->ex_info.exc_cause, (unsigned long)s->ex_info.exc_vaddr,
                  (const char *)s->app_elf_sha256, bt.c_str(), s->exc_bt_info.corrupted ? " (corrupted)" : "");
    snprintf(hex, sizeof hex, "0x%08lx", (unsigned long)s->exc_pc);
    crashLine = String(s->exc_task) + " @ " + hex;
    for (uint32_t i = 1; i < depth && i < 3; i++) {  // bt[0] is the PC again
      snprintf(hex, sizeof hex, " < 0x%08lx", (unsigned long)s->exc_bt_info.bt[i]);
      crashLine += hex;
    }
  }
  free(s);
}

// Fork: the last start that wasn't a wake from sleep, kept in NVS with its
// time. esp_reset_reason() alone, as About's "Running" row shows it, says 8
// (a wake) again after the next sleep, so a restart away from a computer was
// lost by the time anyone looked. A brownout or a watchdog leaves no core dump.
// restartLine (About's row) is declared in sticky-os.ino.

static void restartRecord() {
  esp_reset_reason_t r = esp_reset_reason();
  if (r != ESP_RST_DEEPSLEEP) {
    prefs.putInt("rst_why", (int)r);
    prefs.putULong("rst_at", timeKnown() ? (uint32_t)time(nullptr) : 0);
  }
  if (!prefs.isKey("rst_why")) return;
  int why = prefs.getInt("rst_why", 0);
  StrId id = why == ESP_RST_BROWNOUT ? S_RST_BROWNOUT
           : why == ESP_RST_INT_WDT || why == ESP_RST_TASK_WDT || why == ESP_RST_WDT ? S_RST_WATCHDOG
           : why == ESP_RST_PANIC ? S_RST_CRASH
           : why == ESP_RST_SW ? S_RST_RESTART
           : why == ESP_RST_POWERON ? S_RST_POWER_ON
           : S_RST_OTHER;
  restartLine = id == S_RST_OTHER ? TF(S_RST_OTHER, (long)why) : String(T(id));
  time_t at = (time_t)prefs.getULong("rst_at", 0);
  if (at) {
    char when[40];
    tStrftime(when, sizeof when, T(S_RST_AT), localtime(&at));
    restartLine += when;
  }
  Serial.printf("sticky: last restart: %s\n", restartLine.c_str());
}
