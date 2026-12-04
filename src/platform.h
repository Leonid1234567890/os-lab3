#ifndef PLATFORM_H
#define PLATFORM_H

#include <stdint.h>
#include <stddef.h>

void get_timestamp_str(char *buf, size_t size);
int64_t mono_ms();
void sleep_ms(int ms);
long my_pid();
void self_path(char *buf, size_t size);

#endif