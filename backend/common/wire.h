#ifndef SR_WIRE_H
#define SR_WIRE_H
#include <stddef.h>
#include "protocol.h"
int sr_parse_pilot(const char *line, sr_pilot_msg_t *out);
int sr_parse_chaos(const char *line, sr_chaos_msg_t *out);   /* "X <action>" */
int sr_parse_cfg(const char *line, sr_cfg_msg_t *out);       /* "CFG <key> <value>" */
int sr_format_state(char *buf, size_t n, const sr_state_msg_t *s, const char *source, double ipc_us);
#endif
