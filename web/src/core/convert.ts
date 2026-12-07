// Copyright (C) 2026 Neil Rackett
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The conversion, run by the project's own Python (tools/*.py, and STDL's
// stdlconv.py) in Pyodide: build.sh's data step, so the files come out
// byte for byte the same as a build on a Mac or Linux. Nothing here knows
// about the page; the worker drives it in a browser and
// test/convert.test.ts in Node.

import type { PyodideAPI } from 'pyodide';

/** Pinned, and the same as package.json's: the CDN serves its packages. */
export const PYODIDE_VERSION = '314.0.7';
export const PYODIDE_URL = `https://cdn.jsdelivr.net/pyodide/v${PYODIDE_VERSION}/full/`;

/** The scripts the conversion runs, by file name, all in one folder. */
export const SCRIPTS = ['convert.py', 'amiga.py', 'gmf.py', 'mod2smf.py', 'voc.py', 'stdlconv.py'];

/** A file given to the converter: its path below what was dropped. */
export interface InFile {
	path: string;
	bytes: Uint8Array;
}

/** A file for the Atari: its path in DATA, its version's folder first. */
export interface OutFile {
	name: string;
	bytes: Uint8Array;
}

export interface Options {
	/** false: SPEECH.IDX alone, for a plain ST or a small disk (--no-speech) */
	speech: boolean;
}

const SRC = '/work/src';
const OUT = '/work/out';

/**
 * PATH as a path below the converter's folder: its parts, with nothing
 * empty, "." or ".." among them, so that no name can climb out of it.
 */
export function safePath(path: string): string | null {
	const parts = path.split(/[\\/]+/).filter((p) => p !== '' && p !== '.' && p !== '..');
	return parts.length ? parts.join('/') : null;
}

/**
 * Runs convert.py on FILES, as build.sh runs it on tmp/Simon1, tmp/amiga
 * or tmp/demo: the DOS CD's files, the Amiga's disk images or the files
 * on them, or the CD demo's zip. Each line it prints goes to log; when it
 * stops, the last of them says why. The files for the Atari come back in
 * name order.
 */
export async function convert(
	py: PyodideAPI,
	scripts: Record<string, string>,
	files: InFile[],
	options: Options,
	log: (line: string) => void,
): Promise<OutFile[]> {
	const fs = py.FS;
	fs.mkdirTree('/tools');
	for (const name of SCRIPTS) {
		fs.writeFile(`/tools/${name}`, scripts[name]);
	}
	fs.mkdirTree(SRC);
	for (const file of files) {
		const path = safePath(file.path);
		if (path === null) {
			continue;
		}
		const at = `${SRC}/${path}`;
		fs.mkdirTree(at.slice(0, at.lastIndexOf('/')));
		fs.writeFile(at, file.bytes);
	}

	// the paths the converter prints, as a reader would know them
	let last = '';
	const said = (line: string) => {
		last = line.replaceAll(SRC, 'your files').replaceAll(`${OUT}/`, 'DATA/').replaceAll(OUT, 'DATA');
		log(last);
	};
	py.setStdout({ batched: said });
	py.setStderr({ batched: said });

	const args = ['/tools/convert.py', ...(options.speech ? [] : ['--no-speech']), SRC, OUT];
	py.globals.set('argv', py.toPy(args));
	const code = py.runPython(`
import runpy, sys
sys.argv = list(argv)
try:
    runpy.run_path(sys.argv[0], run_name='__main__')
    code = 0
except SystemExit as e:
    code = e.code if isinstance(e.code, int) else (0 if e.code is None else 1)
code
`) as number;
	if (code !== 0) {
		throw new Error(last.replace(/^convert\.py: /, '') || 'the converter stopped');
	}

	const out: OutFile[] = [];
	const walk = (dir: string, prefix: string) => {
		for (const name of (fs.readdir(dir) as string[]).sort()) {
			if (name === '.' || name === '..') {
				continue;
			}
			const path = `${dir}/${name}`;
			if (fs.isDir(fs.stat(path).mode)) {
				walk(path, `${prefix}${name}/`);
			} else {
				out.push({ name: `${prefix}${name}`, bytes: fs.readFile(path) as Uint8Array });
			}
		}
	};
	walk(OUT, '');
	return out;
}

/** The version the files are, by the folder in DATA they went to. */
export function versionOf(files: OutFile[]): string {
	const folder = files[0]?.name.split('/')[0];
	return folder === 'DOSCD'
		? 'the DOS CD'
		: folder === 'OCS'
			? "the Amiga's disks"
			: folder === 'DEMO'
				? 'the CD demo'
				: 'the game';
}
