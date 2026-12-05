#include "service.h"
#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <zephyr/shell/shell.h>
#include <zephyr/sys/util.h>

static int parse_number(const char *s, double *value)
{
	char *end;
	*value = strtod(s, &end);
	return end == s || *end ? -EINVAL : 0;
}

static int nfc_shell(const struct shell *sh, size_t argc, char **argv)
{
	uint8_t uid[7], color[4];
	struct nfc_request q = {0};
	struct nfc_edit edit = {0};
	if (argc == 2 && !strcmp(argv[1], "scan")) {
		q.action = NFC_SCAN;
	} else if (argc >= 3 && !nfc_parse_uid(argv[2], uid)) {
		q.expected_uid = uid;
		if (argc == 3 && !strcmp(argv[1], "init")) {
			q.action = NFC_INITIALIZE;
		} else if (argc == 4 && !strcmp(argv[1], "remaining")) {
			double value;
			struct nfc_result current;
			int error;
			(void)nfc_last(&current, &error);
			if (parse_number(argv[3], &value) || !isfinite(value) || value < 0 || value > 65535 ||
			    value != (int)value || error || !current.formatted ||
			    memcmp(current.uid, uid, sizeof(uid)) || current.full_g < 0) {
				return -EINVAL;
			}
			q.action = NFC_REMAINING;
			q.remaining_g = (int)value;
			q.expected_remaining_g = current.remaining_g;
			q.expected_full_g = current.full_g;
		} else if (argc == 5 && !strcmp(argv[1], "set")) {
			static const struct {
				const char *name;
				enum spool_key key;
			} fields[] = {{"type", SPOOL_TYPE},
				      {"name", SPOOL_NAME},
				      {"brand", SPOOL_BRAND},
				      {"color", SPOOL_COLOR},
				      {"diameter", SPOOL_DIAMETER},
				      {"full", SPOOL_FULL},
				      {"empty", SPOOL_EMPTY},
				      {"nozzle_min", SPOOL_NOZZLE_MIN},
				      {"nozzle_max", SPOOL_NOZZLE_MAX},
				      {"bed_min", SPOOL_BED_MIN},
				      {"bed_max", SPOOL_BED_MAX}};
			for (size_t i = 0; i < ARRAY_SIZE(fields); ++i) {
				if (!strcmp(fields[i].name, argv[3])) {
					edit.key = fields[i].key;
				}
			}
			if (!edit.key) {
				return -EINVAL;
			}
			if (edit.key == SPOOL_COLOR) {
				size_t n = strlen(argv[4]);
				if ((n != 6 && n != 8) ||
				    !(edit.length = hex2bin(argv[4], n, color, sizeof(color)))) {
					return -EINVAL;
				}
				edit.bytes = color;
			} else if (edit.key == SPOOL_NAME || edit.key == SPOOL_BRAND) {
				edit.bytes = argv[4];
				edit.length = strlen(argv[4]);
			} else if (parse_number(argv[4], &edit.number)) {
				return -EINVAL;
			}
			q.action = NFC_EDIT;
			q.edits = &edit;
			q.count = 1;
		} else {
			return -EINVAL;
		}
	} else {
		return -EINVAL;
	}
	struct nfc_result r;
	int rc = nfc_execute(&q, &r);
	if (rc) {
		switch (rc) {
		case -ENODEV:
			shell_error(sh, "No tag detected. Place one NTAG215 over the antenna.");
			break;
		case -ESTALE:
			shell_error(sh, "Tag or its contents changed. Scan again before writing.");
			break;
		case -EBUSY:
			shell_error(sh, "Reader busy or multiple tags present. Retry with one tag.");
			break;
		default:
			shell_error(sh, "NFC failed (%d)", rc);
			break;
		}
		return rc;
	}
	char hex[15];
	bin2hex(r.uid, 7, hex, sizeof(hex));
	shell_print(sh, "NTAG215 UID=%s %s", hex,
		    r.blank ? "empty (can initialize)" : "OpenPrintTag data");
	if (r.formatted) {
		shell_print(sh, "type=%d name=%s brand=%s color=%s", r.type, r.name, r.brand,
			    r.color);
		shell_print(sh, "full_g=%d empty_g=%d remaining_g=%d", r.full_g, r.empty_g,
			    r.remaining_g);
		shell_print(sh, "diameter_um=%d nozzle_C=%d..%d bed_C=%d..%d",
			    (int)(r.diameter * 1000), r.nozzle_min, r.nozzle_max, r.bed_min,
			    r.bed_max);
	}
	return 0;
}
SHELL_CMD_ARG_REGISTER(nfc, NULL, "scan | init UID | set UID FIELD VALUE | remaining UID GRAMS",
		       nfc_shell, 2, 3);
