// Leaks are not the bug class this integration fuzzes for; keep ASan/UBSan, turn off LeakSanitizer.
extern "C" int __lsan_is_turned_off() { return 1; }
