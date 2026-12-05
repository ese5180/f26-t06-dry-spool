#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <zephyr/shell/shell.h>

#include "spool/calibration.h"
#include "spool/profile.h"
#include "sensors/scale.h"

static bool parse_limit(const char *s, long max, int32_t *out)
{
	char *end;
	long value = strtol(s, &end, 10);
	if (!*s || *end || value < 0 || value > max) {
		return false;
	}
	*out = value;
	return true;
}

static int parse_channel(const char *name)
{
	if (!strcmp(name, "A") || !strcmp(name, "a")) {
		return SCALE_A;
	}
	if (!strcmp(name, "B") || !strcmp(name, "b")) {
		return SCALE_B;
	}
	return -EINVAL;
}

static bool parse_raw(const char *text, int32_t *value)
{
	char *end;
	errno = 0;
	long long raw = strtoll(text, &end, 10);
	if (!*text || *end || errno == ERANGE || raw < INT32_MIN || raw > INT32_MAX) {
		return false;
	}
	*value = (int32_t)raw;
	return true;
}

static int tare(struct profile *p, const char *name)
{
	if (!name) {
		int32_t raw[SCALE_CHANNELS];
		int failed;
		int rc = scale_sample(raw, &failed);
		if (rc) {
			return rc;
		}
		for (unsigned int i = 0; i < SCALE_CHANNELS; ++i) {
			calibration_tare(p, i, raw[i]);
		}
		return 0;
	}
	int channel = parse_channel(name);
	if (channel < 0) {
		return channel;
	}
	int32_t raw;
	int rc = scale_sample_channel((unsigned int)channel, &raw);
	return rc ? rc : calibration_tare(p, (unsigned int)channel, raw);
}

static int calibrate(struct profile *p, const char *name, const char *known_g)
{
	int channel = parse_channel(name);
	int32_t reference_g, raw;
	if (channel < 0 || !p->channel[channel].tared ||
	    !parse_limit(known_g, SCALE_CAPACITY_G, &reference_g) || !reference_g) {
		return -EINVAL;
	}
	int rc = scale_sample_channel((unsigned int)channel, &raw);
	return rc ? rc : calibration_set_reference(p, (unsigned int)channel, raw, reference_g);
}

static int edit_profile(struct profile *p, size_t argc, char **argv)
{
	if (argc == 7 && !strcmp(argv[1], "calpoints")) {
		int channel = parse_channel(argv[2]);
		int32_t g1, g2, raw1, raw2;
		if (channel < 0 || !parse_limit(argv[3], SCALE_CAPACITY_G, &g1) ||
		    !parse_raw(argv[4], &raw1) ||
		    !parse_limit(argv[5], SCALE_CAPACITY_G, &g2) ||
		    !parse_raw(argv[6], &raw2)) {
			return -EINVAL;
		}
		return calibration_set_two_references(p, channel, raw1, g1, raw2, g2);
	}
	if (argc == 2 && !strcmp(argv[1], "zero")) {
		int32_t raw[SCALE_CHANNELS];
		int failed;
		int rc = scale_sample(raw, &failed);
		return rc ? rc : calibration_zero(p, raw);
	}

	if ((argc == 2 || argc == 3) && !strcmp(argv[1], "tare")) {
		return tare(p, argc == 3 ? argv[2] : NULL);
	}
	if (argc == 4 && !strcmp(argv[1], "cal")) {
		return calibrate(p, argv[2], argv[3]);
	}
	if (argc == 4 && !strcmp(argv[1], "spool") && *argv[2] &&
	    strlen(argv[2]) < sizeof(p->spool) &&
	    parse_limit(argv[3], SCALE_CAPACITY_G, &p->empty_g)) {
		strcpy(p->spool, argv[2]);
		return 0;
	}
	if (argc == 5 && !strcmp(argv[1], "limits") && parse_limit(argv[2], 100, &p->rh_off) &&
	    parse_limit(argv[3], 100, &p->rh_on) && p->rh_off < p->rh_on &&
	    parse_limit(argv[4], SCALE_CAPACITY_G, &p->low_g)) {
		p->custom_rh = 1;
		return 0;
	}
	return -EINVAL;
}

static int configure(const struct shell *sh, size_t argc, char **argv)
{
	struct profile p;
	uint32_t revision = profile_get(&p);
	int rc = revision ? edit_profile(&p, argc, argv) : -EAGAIN;
	if (!rc) {
		rc = profile_save(&p, revision);
	}
	if (rc) {
		shell_error(sh, "Configuration unchanged (error %d). See dryspool help.", rc);
	} else {
		shell_print(sh, "Saved.");
	}
	return rc;
}

SHELL_CMD_ARG_REGISTER(dryspool, NULL,
		       "zero | tare [A|B] | cal <A|B> <known_g> | spool <id> "
		       "<empty_g> | limits <off_RH> <on_RH> <low_g> | "
		       "calpoints <A|B> <g1> <raw1> <g2> <raw2>",
		       configure, 2, 5);
