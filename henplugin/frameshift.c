/*
 * Frameshift LV1 exploit runner for henplugin
 *
 * frameshift.h / frameshift_install(): sagemono (GPL-3.0)
 * Integration / hvcall 114 patch / HEN hvcall install: aomsin2526
 */

#include <stdint.h>
#include <sys/syscall.h>
#include <sys/timer.h>

#include "frameshift.h"

int hen_lv1_run_frameshift(void);

/* LV1 peek/poke via payload syscall8 opcode 10 (hvcall 34/35).
 * Available after Frameshift installs 34/35, or when BadWDSD already did. */
static uint64_t hen_lv1_peek64(uint64_t addr)
{
	system_call_8(10, addr, 0, 0, 0, 0, 0, 0, 34);
	return_to_user_prog(uint64_t);
}

static void hen_lv1_poke64(uint64_t addr, uint64_t val)
{
	system_call_8(10, addr, val, 0, 0, 0, 0, 0, 35);
}

static int32_t hen_lv1_hvcall_114(uint64_t phys_addr, uint64_t page_size,
                                  uint64_t size, uint64_t *out_lpar_addr)
{
	system_call_8(10, phys_addr, page_size, size, 0, 0, 0, 0, 114);
	if (out_lpar_addr)
		*out_lpar_addr = p2;
	return_to_user_prog(int32_t);
}

static int32_t hen_lv1_hvcall_115(uint64_t lpar_addr)
{
	system_call_8(10, lpar_addr, 0, 0, 0, 0, 0, 0, 115);
	return_to_user_prog(int32_t);
}

static int hen_lv1_is_hvcall_114_exploited(void)
{
	uint64_t lpar_addr = 0;
	int32_t res;

	res = hen_lv1_hvcall_114(0, 12, 4096, &lpar_addr);
	if (res != 0)
		return 0;

	res = hen_lv1_hvcall_115(lpar_addr);
	if (res != 0)
		return 0;

	return 1;
}

static int is_frameshift_lv1(void)
{
	return (hen_lv1_peek64(0x250) == 0xddccbbaa44332211ULL);
}

static void hen_lv1_install_hvcall(void)
{
	/* SYSCALL8_OPCODE_INSTALL_HEN_HVCALL — BadWDSD_TryInstallHvcall in payload */
	system_call_1(8, 0x1340);
}

/*
 * One attempt: frameshift_install + verify 182 + unrestricted 114 + restore route.
 * Returns 0 on success, non-zero frameshift_install/route status otherwise.
 */
static int32_t do_frameshift(void)
{
	int32_t rc = frameshift_install();

	if (rc != 0)
		return rc;

	if (route_install() != 0)
		return 7;

	if (hc(182, HC182, 0, 0, 0, 0, 0, 0) != PEEK_SIG) {
		route_restore();
		return 8;
	}

	route_restore();

	/* Patch hvcall 114 unrestricted */
	hen_lv1_poke64(0x2DCF50, 0x5400063E60000000ULL);
	hen_lv1_poke64(0x2DCF58, 0x4800002838600000ULL);
	hen_lv1_poke64(0x2DD280, 0x7C08037839200001ULL);

	return 0;
}

#define FRAMESHIFT_MAX_RETRIES  8
#define FRAMESHIFT_RETRY_US     500000  /* 0.5 s between attempts */

/*
 * Run Frameshift with a hard retry cap, then install HEN hvcalls.
 * Returns 1 on full success, 0 on failure (caller shows a message and continues).
 */
int hen_lv1_run_frameshift(void)
{
	int attempt;

	if (is_frameshift_lv1()) {
		/* Already live — still ensure HEN hvcalls are installed */
		if (!hen_lv1_is_hvcall_114_exploited()) {
			/* Marker present but 114 not open: try the 114 patches once */
			hen_lv1_poke64(0x2DCF50, 0x5400063E60000000ULL);
			hen_lv1_poke64(0x2DCF58, 0x4800002838600000ULL);
			hen_lv1_poke64(0x2DD280, 0x7C08037839200001ULL);
		}
		hen_lv1_install_hvcall();
		return 1;
	}

	for (attempt = 0; attempt < FRAMESHIFT_MAX_RETRIES; attempt++) {
		if (do_frameshift() == 0)
			break;
		sys_timer_usleep(FRAMESHIFT_RETRY_US);
	}

	if (attempt >= FRAMESHIFT_MAX_RETRIES)
		return 0;

	if (!hen_lv1_is_hvcall_114_exploited())
		return 0;

	hen_lv1_install_hvcall();

	if (!is_frameshift_lv1())
		return 0;

	return 1;
}
