#pragma once
#include "spool_tag.h"

enum nfc_action {
	NFC_SCAN,
	NFC_INITIALIZE,
	NFC_EDIT,
	NFC_REMAINING,
	NFC_REPLACE, /* Explicitly confirmed replacement of an existing spool. */
	NFC_PROVISION /* Blank tag only: metadata and initial mass in one verified write. */
};
struct nfc_edit {
	enum spool_key key;
	double number;
	const void *bytes;
	size_t length;
	bool clear_empty;
};
struct nfc_request {
	enum nfc_action action;
	const uint8_t *expected_uid;
	const struct nfc_edit *edits;
	size_t count;
	int remaining_g, expected_remaining_g, expected_full_g, expected_empty_g;
	bool check_tare;
};
struct nfc_result {
	uint8_t uid[7];
	bool selected, blank, formatted;
	int type, full_g, empty_g, remaining_g; /* -1 = absent */
	char name[64], brand[32], color[10];
	double nominal_g, tare_g, diameter;
	int nozzle_min, nozzle_max, bed_min, bed_max;
};
int nfc_execute(const struct nfc_request *request, struct nfc_result *result);
/* Background discovery yields to other reader operations and reuses a racing success. */
int nfc_discover(unsigned seen, struct nfc_result *result);
int nfc_parse_uid(const char *s, uint8_t uid[7]);
/* Last completed operation, also updated by the serial and scale paths. */
unsigned nfc_last(struct nfc_result *result, int *error);
void nfc_clear_last(void);
/* Owns weight transaction then reader until end; no RF operation may overlap ADC. */
int nfc_quiet_begin(void);
void nfc_quiet_end(void);
