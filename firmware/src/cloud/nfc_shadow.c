#include "nfc_shadow.h"
#include "nfc/scale_adapter.h"
#include "nfc/service.h"
#include "nfc/weight_baseline.h"
#include <date_time.h>
#include <errno.h>
#include "transport.h"
#include <string.h>
#include <zephyr/sys/util.h>

static cJSON *ack;
static int last_request, command_error;
static unsigned last_revision;
static bool advertised;
static struct nfc_result command_result;

static const struct {
	const char *field;
	enum spool_key key;
} specs[] = {
	{"nominalG", SPOOL_NOMINAL}, {"emptyG", SPOOL_EMPTY}, {"diameter", SPOOL_DIAMETER},
	{"nozzleMin", SPOOL_NOZZLE_MIN}, {"nozzleMax", SPOOL_NOZZLE_MAX},
	{"bedMin", SPOOL_BED_MIN}, {"bedMax", SPOOL_BED_MAX}
};

static int parse_write(const cJSON *cmd, struct nfc_edit edits[4 + ARRAY_SIZE(specs)], uint8_t color[3], size_t *count)
{
	const cJSON *type = cJSON_GetObjectItemCaseSensitive(cmd, "type");
	const char *hex = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(cmd, "color"));
	const char *brand = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(cmd, "brand"));
	const char *name = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(cmd, "name"));
	if (!cJSON_IsNumber(type) || type->valuedouble != type->valueint || type->valueint < 0 ||
	    type->valueint > 65535 || !hex || strlen(hex) != 7 || hex[0] != '#' ||
	    hex2bin(hex + 1, 6, color, 3) != 3 || !name || !*name || strlen(name) > 63 ||
	    (brand && strlen(brand) > 31)) {
		return -EINVAL;
	}
	edits[0] = (struct nfc_edit){.key = SPOOL_TYPE, .number = type->valueint};
	edits[1] = (struct nfc_edit){.key = SPOOL_NAME, .bytes = name, .length = strlen(name)};
	edits[2] = (struct nfc_edit){.key = SPOOL_COLOR, .bytes = color, .length = 3};
	*count = 3;
	if (brand && *brand) {
		edits[(*count)++] = (struct nfc_edit){
			.key = SPOOL_BRAND, .bytes = brand, .length = strlen(brand)};
	}
	const cJSON *values = cJSON_GetObjectItemCaseSensitive(cmd, "specs");
	if (values && !cJSON_IsObject(values) && !cJSON_IsNull(values)) {
		return -EINVAL;
	}
	for (size_t i = 0; i < ARRAY_SIZE(specs); ++i) {
		const cJSON *field = cJSON_GetObjectItemCaseSensitive(values, specs[i].field);
		if (!field || cJSON_IsNull(field)) {
			continue;
		}
		if (!cJSON_IsNumber(field) ||
		    (specs[i].key == SPOOL_NOMINAL && field->valuedouble < 1)) {
			return -ERANGE;
		}
		edits[(*count)++] = (struct nfc_edit){.key = specs[i].key,
						     .number = field->valuedouble,
			.clear_empty = specs[i].key == SPOOL_EMPTY && field->valuedouble == -1};
	}
	return 0;
}

void nfc_shadow_command(const cJSON *cmd)
{
	const cJSON *id = cJSON_GetObjectItemCaseSensitive(cmd, "request");
	const cJSON *expiry = cJSON_GetObjectItemCaseSensitive(cmd, "expires");
	const char *op = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(cmd, "op"));
	if (!op || !cJSON_IsNumber(id) || id->valueint <= 0 || id->valuedouble != id->valueint ||
	    id->valueint == last_request) {
		return;
	}
	int64_t ms;
	if (date_time_now(&ms)) {
		return;
	}
	cJSON *copy = cJSON_Duplicate(cmd, true);
	if (!copy) {
		return;
	}
	cJSON_Delete(ack);
	ack = copy;
	last_request = id->valueint;
	command_result = (struct nfc_result){0};
	if (!cJSON_IsNumber(expiry) || expiry->valuedouble <= ms / 1000 ||
	    expiry->valuedouble > ms / 1000 + 60) {
		command_error = -ETIMEDOUT;
		return;
	}
#ifdef CONFIG_DRYSPOOL_NFC_WEIGHT_TRIGGER
 if (!strcmp(op,"change")) {
  nfc_begin_spool_change(); command_error=0; return;
 }
#endif
 struct nfc_request q = {.action = NFC_SCAN};
	struct nfc_edit edits[4 + ARRAY_SIZE(specs)];
	uint8_t rgb[3], uid[7];
	command_error = 0;
	if (strcmp(op, "scan")) {
		if (nfc_parse_uid(
			    cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(cmd, "uid")),
			    uid)) {
			command_error = -EINVAL;
			return;
		}
		q.expected_uid = uid;
#ifdef CONFIG_DRYSPOOL_NFC_WEIGHT_TRIGGER
		if (!strcmp(op,"sync")) {
			command_error = nfc_sync_weight(uid, &command_result);
			return;
		}
#endif
		if (!strcmp(op, "init")) {
			q.action = NFC_INITIALIZE;
		} else if (!strcmp(op, "write") || !strcmp(op, "provision") || !strcmp(op, "replace")) {
			q.action = NFC_EDIT;
			q.edits = edits;
			command_error = parse_write(cmd, edits, rgb, &q.count);
			if (!command_error && (!strcmp(op, "provision") || !strcmp(op, "replace"))) {
				const cJSON *grams = cJSON_GetObjectItemCaseSensitive(cmd, "initialG");
				if (!cJSON_IsNumber(grams) || grams->valuedouble != grams->valueint ||
				    grams->valueint < (!strcmp(op, "replace") ? 0 : 1) || grams->valueint > 5000) {
					command_error = -ERANGE;
				} else {
					q.action = !strcmp(op, "replace") ? NFC_REPLACE : NFC_PROVISION;
					if (q.action == NFC_REPLACE) {
						const char *confirm = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(cmd, "confirmUid"));
						uint8_t confirmed[7];
						if (nfc_parse_uid(confirm, confirmed) || memcmp(confirmed, uid, 7)) command_error = -EINVAL;
					}
					q.remaining_g = grams->valueint;
				}
			}
		} else {
			command_error = -EINVAL;
		}
	}
	if (!command_error) {
		command_error = nfc_execute(&q, &command_result);
	}
}

static const char *outcome(int error)
{
	switch (error) {
	case 0:
		return "ok";
	case -ENODEV:
		return "absent";
	case -EAGAIN:
		return "unstable";
	case -ERANGE:
		return "range";
	case -ESTALE:
		return "changed";
	case -ETIMEDOUT:
		return "expired";
	case -EBUSY:
		return "busy";
	case -EACCES:
		return "locked";
	case -ENOTSUP:
	case -EBADMSG:
	case -ENODATA:
		return "unsupported";
	default:
		return "failed";
	}
}

int nfc_shadow_report(void)
{
	struct nfc_result r;
	int error;
	unsigned rev = nfc_last(&r, &error);
	if (advertised && rev == last_revision && !ack) {
		return 0;
	}
	cJSON *root = cJSON_CreateObject();
	cJSON *state = cJSON_AddObjectToObject(root, "nfc");
	char uid[15] = "";
	if (r.selected) {
		bin2hex(r.uid, 7, uid, sizeof(uid));
	}
	bool reset_pending = false;
#ifdef CONFIG_DRYSPOOL_NFC_WEIGHT_TRIGGER
	struct weight_baseline baseline;
	if (r.selected) reset_pending = weight_baseline_load(r.uid, &baseline) == -EINPROGRESS;
#endif
	bool data = rev && !error && r.formatted;
	bool ok = state && cJSON_AddNumberToObject(state, "api", IS_ENABLED(CONFIG_DRYSPOOL_NFC_WEIGHT_TRIGGER) ? 6 : 3) &&
		  cJSON_AddBoolToObject(state, "resetPending", reset_pending) &&
		  cJSON_AddStringToObject(state, "state",
					  !rev      ? "idle"
					  : error   ? outcome(error)
					  : r.blank ? "blank"
						    : "ready") &&
		  cJSON_AddStringToObject(state, "uid", uid) &&
		  cJSON_AddStringToObject(state, "name", data ? r.name : "") &&
		  cJSON_AddStringToObject(state, "brand", data ? r.brand : "") &&
		  cJSON_AddStringToObject(state, "color", data ? r.color : "") &&
		  cJSON_AddNumberToObject(state, "type", data ? r.type : -1) &&
		  cJSON_AddNumberToObject(state, "nominalG", data ? r.nominal_g : -1) &&
		  cJSON_AddNumberToObject(state, "emptyG", data ? r.tare_g : -1) &&
		  cJSON_AddNumberToObject(state, "diameter", data ? r.diameter : -1) &&
		  cJSON_AddNumberToObject(state, "nozzleMin", data ? r.nozzle_min : -1) &&
		  cJSON_AddNumberToObject(state, "nozzleMax", data ? r.nozzle_max : -1) &&
		  cJSON_AddNumberToObject(state, "bedMin", data ? r.bed_min : -1) &&
		  cJSON_AddNumberToObject(state, "bedMax", data ? r.bed_max : -1) &&
		  cJSON_AddNumberToObject(state, "remaining", data ? r.remaining_g : -1);
	if (ok && ack) {
		cJSON *config = cJSON_AddObjectToObject(root, "config");
		ok = config && cJSON_AddItemReferenceToObject(config, "nfc", ack) &&
		     cJSON_AddNumberToObject(state, "request", last_request) &&
		     cJSON_AddStringToObject(state, "outcome", outcome(command_error));
	}
	char *json = ok ? cJSON_PrintUnformatted(root) : NULL;
	int rc = json ? dryspool_cloud_report(json) : -ENOMEM;
	cJSON_free(json);
	cJSON_Delete(root);
	if (!rc) {
#ifdef CONFIG_NRF_CLOUD_COAP
		cJSON_Delete(ack);
		ack = NULL;
#endif
		advertised = true;
		last_revision = rev;
	}
	return rc;
}
