#pragma once
#define LOG_MODULE_REGISTER(...)
void test_log(const char *, ...);
#define LOG_INF(...) test_log(__VA_ARGS__)
#define LOG_WRN(...) test_log(__VA_ARGS__)
