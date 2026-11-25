#include "ntag215.h"
#include <errno.h>
#include <string.h>
#include "rfal_nfca.h"
#include "rfal_t2t.h"

int ntag215_select(struct ntag215 *tag)
{
	rfalNfcaListenDevice devices[2];
	rfalNfcaSensRes sense;
	uint8_t count = 0;
	uint8_t cmd = 0x60; /* NXP GET_VERSION */
	uint16_t len = 0;
	uint8_t pages[16];
	static const uint8_t version[] = {0, 4, 4, 2, 1, 0, 0x11, 3};

	memset(tag, 0, sizeof(*tag));
	if (rfalNfcaPollerInitialize() || rfalFieldOnAndStartGT()) {
		return -EIO;
	}
	if (rfalNfcaPollerCheckPresence(RFAL_14443A_SHORTFRAME_CMD_REQA, &sense)) {
		return -ENODEV;
	}
	/* REQA already woke the tag. Keep its ATQA for ISO cascade selection. */
	nfc_delay_ms(3);
	devices[0].sensRes = sense;
	if (rfalNfcaPollerFullCollisionResolution(RFAL_COMPLIANCE_MODE_ISO, 2, devices, &count)) {
		return -EIO;
	}
	if (count != 1) {
		return -EBUSY;
	}
	if (devices[0].nfcId1Len != sizeof(tag->uid)) {
		return -ENOTSUP;
	}
	memcpy(tag->uid, devices[0].nfcId1, sizeof(tag->uid));
	if (rfalTransceiveBlockingTxRx(&cmd, 1, tag->version, sizeof(tag->version), &len,
				       RFAL_TXRX_FLAGS_DEFAULT, rfalConvMsTo1fc(10)) ||
	    len != sizeof(tag->version)) {
		return -EIO;
	}
	if (memcmp(version, tag->version, sizeof(version))) {
		return -ENOTSUP;
	}
	if (rfalT2TPollerRead(3, pages, sizeof(pages), &len) || len != sizeof(pages)) {
		return -EIO;
	}
	memcpy(tag->cc, pages, sizeof(tag->cc));
	return 0;
}

void ntag215_close(void)
{
	rfalFieldOff();
}
