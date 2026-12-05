/* Pin the worker to the vendor version in .gitmodules. Its TXE/FDT waits
 * depend on an IRQ from the reader. Bound a stalled state and use RFAL's
 * own failure path to clean up the peripheral on a disconnected wire. */
#include "rfal_rfst25r200.c"

void nfc_watch_worker(void)
{
	static rfalTransceiveState previous;
	static uint32_t since;
	rfalTransceiveState state = gRFAL.TxRx.state;
	uint32_t now = nfc_time_ms();
	if (state == RFAL_TXRX_STATE_IDLE || previous != state) {
		previous = state;
		since = now;
	} else if (gRFAL.TxRx.status == RFAL_ERR_BUSY && now - since >= 100) {
		gRFAL.TxRx.status = RFAL_ERR_TIMEOUT;
		gRFAL.TxRx.state =
			rfalIsTransceiveInTx() ? RFAL_TXRX_STATE_TX_FAIL : RFAL_TXRX_STATE_RX_FAIL;
	}
}
