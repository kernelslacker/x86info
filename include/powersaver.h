#pragma once

/*
 *  Licensed under the terms of the GNU GPL License version 2.
 *
 *  Powersaver MSR definitions.
 */

#define MSR_POWERSAVER	0x110a

/* Longhaul v2 (Ezra) and PowerSaver (Ezra-T/Nehemiah) use this layout.
 * Longhaul v1 (Samuel and Samuel 2 stepping 0) uses BCR2 at 0x1147.
 */
union msr_powersaver {
	struct {
		unsigned RevisionID:4,	/* 3:0 */
		RevisionKey:4,		/* 7:4 */
		EnableSoftBusRatio:1,	/* 8 */
		EnableSoftVID:1,	/* 9 */
		EnableSoftBSEL:1,	/* 10 */
		Reserved:3,		/* 11:13 */
		SoftBusRatio4:1,	/* 14 */
		VRMRev:1,		/* 15 */
		SoftBusRatio:4,		/* 19:16 */
		SoftVID:5,		/* 24:20 */
		Reserved2:3,		/* 27:25 */
		SoftBSEL:2,		/* 29:28 */
		Reserved3:2,		/* 31:30 */
		MaxMHzBR:4,		/* 35:32 */
		MaximumVID:5,		/* 40:36 */
		MaxMHzFSB:2,		/* 42:41 */
		MaxMHzBR4:1,		/* 43 */
		Reserved4:4,		/* 47:44 */
		MinMHzBR:4,		/* 51:48 */
		MinimumVID:5,		/* 56:52 */
		MinMHzFSB:2,		/* 58:57 */
		MinMHzBR4:1,		/* 59 */
		Reserved5:4;		/* 63:60 */
	} bits;
	unsigned long long val;
};
