// Copyright (C) 2026 Neil Rackett
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The program in the zip: fetched only when it is one, and beside DATA;
// and what was dropped, as the converter is given it.

import { unzipSync } from 'fflate';
import { afterEach, describe, expect, it, vi } from 'vitest';
import { belowFolder, isJunk } from '../src/core/files';
import { PROGRAM, PROGRAM_URL, fetchProgram } from '../src/core/program';
import { buildZip } from '../src/core/zip';

const TOS = new Uint8Array(64);
TOS.set([0x60, 0x1a]);

describe('fetchProgram', () => {
	afterEach(() => vi.unstubAllGlobals());

	it('returns a TOS program', async () => {
		const fetch = vi.fn(async () => new Response(TOS));
		vi.stubGlobal('fetch', fetch);
		expect(await fetchProgram()).toEqual(TOS);
		expect(fetch).toHaveBeenCalledWith(PROGRAM_URL, { cache: 'no-store' });
	});

	it('returns null for anything else', async () => {
		vi.stubGlobal('fetch', async () => new Response('<html>'));
		expect(await fetchProgram()).toBeNull();
		vi.stubGlobal('fetch', async () => new Response(TOS, { status: 404 }));
		expect(await fetchProgram()).toBeNull();
	});

	it('returns null when the fetch is refused', async () => {
		vi.stubGlobal('fetch', async () => {
			throw new TypeError('Failed to fetch');
		});
		expect(await fetchProgram()).toBeNull();
	});
});

describe('buildZip', () => {
	const files = [{ name: 'DEMO/GAMEPC', bytes: new Uint8Array([1, 2, 3]) }];

	it('puts the program beside DATA, and the files in their version', () => {
		const names = Object.keys(unzipSync(buildZip(files, TOS)));
		expect(names.sort()).toEqual(['SIMON/DATA/DEMO/GAMEPC', `SIMON/${PROGRAM}`]);
	});

	it('leaves it out when there is none', () => {
		expect(Object.keys(unzipSync(buildZip(files)))).toEqual(['SIMON/DATA/DEMO/GAMEPC']);
	});
});

describe('belowFolder', () => {
	it('takes off a dropped folder', () => {
		expect(belowFolder(['/Simon1/SIMON.GME', '/Simon1/GAMEPC'])).toEqual(['SIMON.GME', 'GAMEPC']);
		expect(belowFolder(['amiga/disk1.adf', 'amiga/disk2.adf'])).toEqual(['disk1.adf', 'disk2.adf']);
		expect(belowFolder(['/demo/!STS_CDDEM/DATA'])).toEqual(['!STS_CDDEM/DATA']);
	});

	it('keeps files dropped on their own, and folders side by side', () => {
		expect(belowFolder(['SIMON.GME', 'GAMEPC'])).toEqual(['SIMON.GME', 'GAMEPC']);
		expect(belowFolder(['simon1-dos-cd-demo-en.zip'])).toEqual(['simon1-dos-cd-demo-en.zip']);
		expect(belowFolder(['/a/x', '/b/y'])).toEqual(['a/x', 'b/y']);
		expect(belowFolder(['/a/x', 'y'])).toEqual(['a/x', 'y']);
	});
});

describe('isJunk', () => {
	it('knows what a Mac or Windows leaves', () => {
		expect(isJunk('Simon1/.DS_Store')).toBe(true);
		expect(isJunk('._SIMON.GME')).toBe(true);
		expect(isJunk('Thumbs.db')).toBe(true);
		expect(isJunk('SIMON.GME')).toBe(false);
	});
});
