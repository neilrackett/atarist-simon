// Copyright (C) 2026 Neil Rackett
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The web converter against build.sh: run in Node, through the same Pyodide
// the page uses, its files must be byte for byte the ones in ../dist/DATA.
// It needs the CD demo's zip, as ScummVM serves it, in ../tmp/demo, and a
// dist/DATA/DEMO made from it by build.sh or make data, and skips itself
// when either is missing; the same for the CD's files in ../tmp/Simon1 and
// the Amiga's disks in ../tmp/amiga, where a developer has them. GitHub's
// runners fetch the demo from ScummVM for each run
// (.github/workflows/demo.yml): no game data goes into this repository.

import { existsSync, readdirSync, readFileSync, statSync } from 'node:fs';
import { join } from 'node:path';
import { loadPyodide } from 'pyodide';
import { describe, expect, it } from 'vitest';
import { PYODIDE_VERSION, SCRIPTS, convert, safePath, versionOf, type InFile } from '../src/core/convert';

const REPO = join(import.meta.dirname, '..', '..');
const DEMO = join(REPO, 'tmp', 'demo');
const DATA = join(REPO, 'dist', 'DATA');
const zip = existsSync(DEMO) ? readdirSync(DEMO).find((n) => n.toLowerCase().endsWith('.zip')) : undefined;
const have = zip !== undefined && existsSync(join(DATA, 'DEMO', 'SIMON.GME'));
// the game itself, where a developer has it: its files and what build.sh
// made of them
const CD = join(REPO, 'tmp', 'Simon1');
const AMIGA = join(REPO, 'tmp', 'amiga');
const haveCD = existsSync(CD) && existsSync(join(DATA, 'DOSCD', 'SIMON.GME'));
const haveAmiga = existsSync(AMIGA) && existsSync(join(DATA, 'OCS', 'GAMEPC'));

/** Every file in DIR, its path below DIR. */
function filesIn(dir: string, below = ''): InFile[] {
	return readdirSync(dir).flatMap((name) => {
		const path = join(dir, name);
		return statSync(path).isDirectory()
			? filesIn(path, `${below}${name}/`)
			: [{ path: `${below}${name}`, bytes: new Uint8Array(readFileSync(path)) }];
	});
}

/** FILES converted in Pyodide, and compared with dist/DATA/FOLDER. */
async function sameAsBuild(files: InFile[], folder: string): Promise<void> {
	const py = await loadPyodide();
	expect(py.version).toBe(PYODIDE_VERSION);
	const scripts = Object.fromEntries(SCRIPTS.map((n) => [n, script(n)]));

	const t0 = Date.now();
	const out = await convert(py, scripts, files, { speech: true }, () => {});
	console.log(`${folder} converted in ${((Date.now() - t0) / 1000).toFixed(1)} s`);

	// every file build.sh makes, and no others
	const dist = join(DATA, folder);
	const expected = readdirSync(dist)
		.filter((n) => statSync(join(dist, n)).isFile())
		.map((n) => `${folder}/${n}`)
		.sort();
	expect(out.map((f) => f.name)).toEqual(expected);
	for (const file of out) {
		const want = readFileSync(join(dist, file.name.slice(folder.length + 1)));
		expect(Buffer.compare(Buffer.from(file.bytes), want), file.name).toBe(0);
	}
}

function script(name: string): string {
	const path =
		name === 'stdlconv.py'
			? join(REPO, 'extern', 'stdl', 'tools', 'stdlconv', name)
			: join(REPO, 'tools', name);
	return readFileSync(path, 'utf8');
}

describe('safePath', () => {
	it('keeps a path below the folder', () => {
		expect(safePath('SIMON.GME')).toBe('SIMON.GME');
		expect(safePath('!STS_CDDEM/EXECUTE/GAMEBASE')).toBe('!STS_CDDEM/EXECUTE/GAMEBASE');
		expect(safePath('../../etc/passwd')).toBe('etc/passwd');
		expect(safePath('/a//./b\\c')).toBe('a/b/c');
		expect(safePath('../')).toBeNull();
	});
});

describe('versionOf', () => {
	it('names the version by its folder in DATA', () => {
		const one = (name: string) => [{ name, bytes: new Uint8Array() }];
		expect(versionOf(one('DOSCD/GAMEPC'))).toBe('the DOS CD');
		expect(versionOf(one('OCS/GAMEPC'))).toBe("the Amiga's disks");
		expect(versionOf(one('DEMO/GAMEPC'))).toBe('the CD demo');
	});
});

describe.skipIf(!have)('convert', () => {
	it('makes the files build.sh makes from the demo', { timeout: 15 * 60 * 1000 }, async () => {
		const bytes = new Uint8Array(readFileSync(join(DEMO, zip as string)));
		await sameAsBuild([{ path: zip as string, bytes }], 'DEMO');
	});

	it('says why when the files are not the game', { timeout: 5 * 60 * 1000 }, async () => {
		const py = await loadPyodide();
		const scripts = Object.fromEntries(SCRIPTS.map((n) => [n, script(n)]));
		await expect(
			convert(py, scripts, [{ path: 'GAMEPC', bytes: new Uint8Array(10) }], { speech: true }, () => {}),
		).rejects.toThrow(/no ICON\.DAT in your files: Simon wants/);
	});
});

describe.skipIf(!haveCD)('convert the CD', () => {
	it('makes the files build.sh makes', { timeout: 30 * 60 * 1000 }, async () => {
		await sameAsBuild(filesIn(CD), 'DOSCD');
	});
});

describe.skipIf(!haveAmiga)("convert the Amiga's disks", () => {
	it('makes the files build.sh makes', { timeout: 30 * 60 * 1000 }, async () => {
		await sameAsBuild(filesIn(AMIGA), 'OCS');
	});
});
