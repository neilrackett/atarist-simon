// Copyright (C) 2026 Neil Rackett
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The download: the converted files in a SIMON folder's DATA folder, in
// their version's folder (DOSCD, OCS or DEMO), and SIMON.TOS beside DATA
// when the page could fetch it.

import { zipSync, type Zippable } from 'fflate';
import type { OutFile } from './convert';
import { PROGRAM } from './program';

export const FOLDER = 'SIMON';

/** The folder beside SIMON.TOS that the program reads its data from. */
export const DATA = 'DATA';

/** The zip's own name. */
export const ZIP = `${FOLDER}-DATA.zip`;

/**
 * Every entry is stored, not deflated, as RExtract's are: a strict reader
 * such as Windows' own refuses some of what fflate deflates, and the
 * speech, most of it, would not shrink much anyway.
 */
export function buildZip(files: OutFile[], program: Uint8Array | null = null): Uint8Array {
	const entries: Zippable = {};
	if (program) {
		entries[`${FOLDER}/${PROGRAM}`] = program;
	}
	for (const file of files) {
		entries[`${FOLDER}/${DATA}/${file.name}`] = file.bytes;
	}
	return zipSync(entries, { level: 0 });
}
