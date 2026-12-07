// Copyright (C) 2026 Neil Rackett
// SPDX-License-Identifier: GPL-3.0-or-later

import './main.css';
import { versionOf, type OutFile } from './core/convert';
import { belowFolder, isJunk } from './core/files';
import { PROGRAM, RELEASE_URL, fetchProgram } from './core/program';
import { DATA, FOLDER, ZIP, buildZip } from './core/zip';
import type { ConvertRequest, ConvertResponse } from './worker';

type StepState = 'waiting' | 'working' | 'done' | 'failed';
type StepId = 'files' | 'loading' | 'converting' | 'program';

const STEPS: { id: StepId; label: string }[] = [
	{ id: 'files', label: 'Your files' },
	{ id: 'loading', label: 'Python, in this browser' },
	{ id: 'converting', label: 'Checking and converting them for the Atari' },
	{ id: 'program', label: `${PROGRAM}, the program` },
];

const SITE = `<a href="${RELEASE_URL}" target="_blank">the latest release</a>`;

interface Given {
	path: string;
	data: ArrayBuffer;
}

let given: Given[] | null = null;
let state: Record<StepId, StepState> = blank();
let detail: Partial<Record<StepId, string>> = {};
let files: OutFile[] | null = null;
// whether the files converted have the speech, to offer a conversion again
// when the box is changed after
let convertedSpeech = true;
// the program, fetched while the data converts; null if it couldn't be
let program: Uint8Array | null = null;
let programFetched: Promise<void> = Promise.resolve();
// which conversion is current, so that a fetch from before Start again is ignored
let run = 0;
let worker: Worker | null = null;
let started = 0;
let ticker = 0;

const el = <T extends HTMLElement>(id: string): T => document.getElementById(id) as T;
const dropZone = el<HTMLElement>('drop');
const picker = el<HTMLInputElement>('picker');
const folderPicker = el<HTMLInputElement>('folder-picker');
const noSpeech = el<HTMLInputElement>('no-speech');
const stepList = el<HTMLUListElement>('steps');
const messages = el<HTMLElement>('messages');
const convertButton = el<HTMLButtonElement>('convert');
const saveButton = el<HTMLButtonElement>('save');
const resetButton = el<HTMLButtonElement>('reset');
const themeButton = el<HTMLButtonElement>('theme');

function blank(): Record<StepId, StepState> {
	return { files: 'waiting', loading: 'waiting', converting: 'waiting', program: 'waiting' };
}

// --- colour theme ----------------------------------------------------

type Theme = 'system' | 'light' | 'dark';

const THEME_KEY = 'simon-theme';
const THEME_CYCLE: Theme[] = ['system', 'light', 'dark'];

/**
 * The page follows the machine unless a reader says otherwise, and the
 * choice is remembered in this browser only. Every localStorage call is
 * wrapped: with site data blocked the accessor throws, and a colour
 * preference is not worth a page that will not start.
 */
function storedTheme(): Theme {
	try {
		const value = localStorage.getItem(THEME_KEY);
		return value === 'light' || value === 'dark' ? value : 'system';
	} catch {
		return 'system';
	}
}

let theme: Theme = storedTheme();

function applyTheme(next: Theme): void {
	theme = next;
	if (next === 'system') {
		delete document.documentElement.dataset.theme;
	} else {
		document.documentElement.dataset.theme = next;
	}
	themeButton.textContent = next;
	themeButton.setAttribute('aria-label', `Colour theme: ${next}. Press to change it.`);
	try {
		if (next === 'system') {
			localStorage.removeItem(THEME_KEY);
		} else {
			localStorage.setItem(THEME_KEY, next);
		}
	} catch {
		// Nothing to do: the page still looks right for this visit.
	}
}

// --- the files -------------------------------------------------------

/** A file, and its path as the drop or the picker gave it. */
interface Picked {
	path: string;
	file: File;
}

/**
 * Every file under ENTRIES, a dropped folder's too. The entries are taken
 * from the drop event at once, as its items go when it returns.
 */
async function walkEntries(entries: FileSystemEntry[]): Promise<Picked[]> {
	const out: Picked[] = [];
	const walk = async (entry: FileSystemEntry): Promise<void> => {
		if (entry.isFile) {
			const file = await new Promise<File>((resolve, reject) =>
				(entry as FileSystemFileEntry).file(resolve, reject),
			);
			out.push({ path: entry.fullPath, file });
		} else if (entry.isDirectory) {
			const reader = (entry as FileSystemDirectoryEntry).createReader();
			// a folder's entries come a batch at a time, until a batch is empty
			for (;;) {
				const batch = await new Promise<FileSystemEntry[]>((resolve, reject) =>
					reader.readEntries(resolve, reject),
				);
				if (batch.length === 0) {
					break;
				}
				for (const e of batch) {
					await walk(e);
				}
			}
		}
	};
	for (const entry of entries) {
		await walk(entry);
	}
	return out;
}

async function accept(picked: Picked[]): Promise<void> {
	if (picked.length === 0 || worker) {
		return;
	}
	reset();
	const mine = run;
	state.files = 'working';
	render();
	const paths = belowFolder(picked.map((p) => p.path));
	const chosen = picked
		.map((p, i) => ({ path: paths[i], file: p.file }))
		.filter((p) => p.path !== '' && !isJunk(p.path));
	let read: Given[];
	try {
		read = await Promise.all(chosen.map(async (p) => ({ path: p.path, data: await p.file.arrayBuffer() })));
	} catch (e) {
		if (mine === run) {
			state.files = 'failed';
			detail.files = `couldn't be read: ${escapeHtml((e as Error).message)}`;
			render();
		}
		return;
	}
	if (mine !== run) {
		return;
	}
	if (read.length === 0) {
		state.files = 'failed';
		detail.files = 'no files in what was dropped';
		render();
		return;
	}
	const mb = (read.reduce((n, g) => n + g.data.byteLength, 0) / 1048576).toFixed(1);
	state.files = 'done';
	detail.files =
		read.length === 1
			? `${escapeHtml(read[0].path)} &middot; ${mb}MB`
			: `${read.length} files &middot; ${mb}MB`;
	given = read;
	// at once: nothing in a conversion waits on a click, as the zip
	// downloads a minute or two after one anyway; only saving to a folder
	// needs its own
	convert();
}

// --- converting ------------------------------------------------------

function convert(): void {
	if (!given || worker) {
		return;
	}
	files = null;
	program = null;
	state.loading = state.converting = state.program = 'waiting';
	detail.loading = detail.converting = detail.program = '';
	// the worker takes its own copies, so that Convert again has them still
	const request: ConvertRequest = {
		files: given.map((g) => ({ path: g.path, bytes: g.data.slice(0) })),
		speech: !noSpeech.checked,
	};
	convertedSpeech = request.speech;
	worker = new Worker(new URL('./worker.ts', import.meta.url), { type: 'module' });
	let current: 'loading' | 'converting' = 'loading';
	worker.onmessage = (event: MessageEvent<ConvertResponse>) => {
		const response = event.data;
		if (response.type === 'stage') {
			if (current !== response.stage) {
				state[current] = 'done';
			}
			current = response.stage;
			state[current] = 'working';
			detail[current] = '';
		} else if (response.type === 'log') {
			detail[current] = escapeHtml(response.line.trim());
		} else if (response.type === 'done') {
			state[current] = 'done';
			files = response.files;
			detail[current] = `${escapeHtml(versionOf(files))} &middot; ${files.length} files for the Atari`;
			finish();
		} else {
			state[current] = 'failed';
			detail[current] = escapeHtml(response.message);
			finish();
		}
		render();
	};
	worker.onerror = (event) => {
		state[current] = 'failed';
		detail[current] = escapeHtml(event.message || 'the converter stopped');
		finish();
		render();
	};
	started = Date.now();
	ticker = window.setInterval(render, 1000);
	programFetched = getProgram(run);
	worker.postMessage(
		request,
		request.files.map((f) => f.bytes),
	);
	render();
}

/**
 * Once a conversion, so that each counts as one download where the site
 * counts them.
 */
async function getProgram(mine: number): Promise<void> {
	state.program = 'working';
	render();
	const bytes = await fetchProgram();
	if (mine !== run) {
		return;
	}
	program = bytes;
	state.program = bytes ? 'done' : 'failed';
	detail.program = bytes
		? `from neilrackett.com &middot; ${Math.round(bytes.length / 1024)}KB`
		: `couldn't be fetched: download it from ${SITE}`;
	render();
}

function finish(): void {
	worker?.terminate();
	worker = null;
	window.clearInterval(ticker);
	if (files) {
		const mine = run;
		void programFetched.then(() => mine === run && download());
	}
}

function download(): void {
	if (!files) {
		return;
	}
	const zip = buildZip(files, program);
	const url = URL.createObjectURL(new Blob([zip as BlobPart], { type: 'application/zip' }));
	const a = document.createElement('a');
	a.href = url;
	a.download = ZIP;
	a.click();
	URL.revokeObjectURL(url);
}

/**
 * Chrome and Edge can write the files straight into a folder, which saves
 * unzipping them and moving them by hand. Everywhere else the zip is the
 * answer, so this button only appears where it works.
 */
async function saveToFolder(): Promise<void> {
	if (!files) {
		return;
	}
	try {
		const picked = await (window as unknown as {
			showDirectoryPicker(options?: { mode?: string }): Promise<FileSystemDirectoryHandle>;
		}).showDirectoryPicker({ mode: 'readwrite' });
		// after picking: the picker opens only while the click is fresh
		await programFetched;
		const write = async (folder: FileSystemDirectoryHandle, name: string, bytes: Uint8Array) => {
			const handle = await folder.getFileHandle(name, { create: true });
			const stream = await handle.createWritable();
			await stream.write(bytes as BufferSource);
			await stream.close();
		};
		const data = await picked.getDirectoryHandle(DATA, { create: true });
		for (const file of files) {
			// DATA's own folders: the version's, DOSCD, OCS or DEMO
			const parts = file.name.split('/');
			let folder = data;
			for (const part of parts.slice(0, -1)) {
				folder = await folder.getDirectoryHandle(part, { create: true });
			}
			await write(folder, parts[parts.length - 1], file.bytes);
		}
		if (program) {
			await write(picked, PROGRAM, program);
			messages.innerHTML =
				`<p><strong>${files.length} files written to a <code>${DATA}</code> folder in the folder you ` +
				`chose, and <code>${PROGRAM}</code> beside it.</strong></p>` +
				`<p>Copy the folder to your Atari's hard disk and run <code>${PROGRAM}</code>.</p>`;
		} else {
			messages.innerHTML =
				`<p><strong>${files.length} files written to a <code>${DATA}</code> folder in the folder you chose.</strong></p>` +
				`<p>Put <code>${PROGRAM}</code>, from ${SITE}, in the folder you chose, beside <code>${DATA}</code>, ` +
				`copy it to your Atari's hard disk and run <code>${PROGRAM}</code>.</p>`;
		}
	} catch (e) {
		const err = e as Error;
		if (err.name !== 'AbortError') {
			messages.innerHTML = `<p class="bad">Could not write the folder: ${escapeHtml(err.message)}</p>`;
		}
	}
}

function reset(): void {
	run++;
	given = null;
	state = blank();
	detail = {};
	files = null;
	program = null;
	picker.value = '';
	folderPicker.value = '';
	render();
}

// --- rendering -------------------------------------------------------

const LABEL: Record<StepState, string> = { waiting: 'Waiting', working: 'Working', done: 'Done', failed: 'Failed' };
const CLASS: Record<StepState, string> = { waiting: '', working: 'busy', done: 'ok', failed: 'bad' };

function escapeHtml(s: string): string {
	return s.replace(/[&<>"]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' })[c] as string);
}

function render(): void {
	stepList.innerHTML = STEPS.map(({ id, label }, i) => {
		// a step at work shows the time since the conversion began
		let shown = LABEL[state[id]];
		if (state[id] === 'working' && id !== 'files') {
			const s = Math.floor((Date.now() - started) / 1000);
			shown = `${Math.floor(s / 60)}:${String(s % 60).padStart(2, '0')}`;
		}
		const more = detail[id];
		return `<li class="slot ${CLASS[state[id]]}">
			<span class="no">${i + 1}</span>
			<span class="name">${label}${more ? `<span class="detail">${more}</span>` : ''}</span>
			<span class="state">${shown}</span>
		</li>`;
	}).join('');

	const busy = worker !== null;
	// to try again after Python stopped loading (the network, most likely),
	// or with the speech box changed; files that are not the game stay so
	convertButton.hidden =
		!given ||
		busy ||
		(files !== null && convertedSpeech === !noSpeech.checked) ||
		(!files && state.loading !== 'failed');
	saveButton.hidden = files === null || !('showDirectoryPicker' in window);
	resetButton.hidden = busy || (state.files === 'waiting' && !files);
	dropZone.classList.toggle('disabled', busy);
	noSpeech.disabled = busy;

	if (files && state.program === 'working') {
		messages.innerHTML = `<p>Converted. The zip downloads when <code>${PROGRAM}</code> has come.</p>`;
	} else if (files) {
		const all = files.map((f) => f.bytes).concat(program ? [program] : []);
		const mb = (all.reduce((n, b) => n + b.length, 0) / 1048576).toFixed(1);
		messages.innerHTML =
			`<p><strong>${all.length} files, ${mb}MB, in ${ZIP}.</strong></p>` +
			(program
				? `<p>Unzip it, copy the <code>${FOLDER}</code> folder to your Atari's hard disk and run ` +
					`<code>${PROGRAM}</code>.</p>`
				: `<p>Unzip it, put <code>${PROGRAM}</code>, from ${SITE}, in the <code>${FOLDER}</code> folder, ` +
					`beside <code>${DATA}</code>, copy the folder to your Atari's hard disk and run ` +
					`<code>${PROGRAM}</code>.</p>`) +
			'<p><button type="button" id="again" class="link">Download the zip again</button></p>';
		el<HTMLButtonElement>('again').addEventListener('click', download);
	} else if (busy) {
		messages.innerHTML =
			'<p>Keep this tab open while it works: the conversion takes about a minute with the ' +
			"CD's speech, and the zip downloads when it is done.</p>";
	} else if (state.loading === 'failed') {
		messages.innerHTML =
			'<p class="bad">The conversion stopped. Starting again may help if the network dropped while ' +
			'Python was loading.</p>';
	} else {
		messages.innerHTML = '';
	}
}

// --- wiring ----------------------------------------------------------

dropZone.addEventListener('click', () => picker.click());
dropZone.addEventListener('keydown', (e) => {
	if (e.key === 'Enter' || e.key === ' ') {
		e.preventDefault();
		picker.click();
	}
});
picker.addEventListener('change', () =>
	void accept(Array.from(picker.files ?? [], (file) => ({ path: file.name, file }))),
);
folderPicker.addEventListener('change', () =>
	void accept(Array.from(folderPicker.files ?? [], (file) => ({ path: file.webkitRelativePath || file.name, file }))),
);

for (const type of ['dragenter', 'dragover'] as const) {
	dropZone.addEventListener(type, (e) => {
		e.preventDefault();
		dropZone.classList.add('over');
	});
}
for (const type of ['dragleave', 'drop'] as const) {
	dropZone.addEventListener(type, () => dropZone.classList.remove('over'));
}
dropZone.addEventListener('drop', (e) => {
	e.preventDefault();
	const transfer = e.dataTransfer;
	if (!transfer || worker) {
		return;
	}
	const entries = Array.from(transfer.items, (item) => item.webkitGetAsEntry?.() ?? null).filter(
		(entry): entry is FileSystemEntry => entry !== null,
	);
	if (entries.length > 0) {
		void walkEntries(entries).then(accept);
	} else {
		void accept(Array.from(transfer.files, (file) => ({ path: file.name, file })));
	}
});
// Anywhere on the page, so a near miss still works.
window.addEventListener('dragover', (e) => e.preventDefault());
window.addEventListener('drop', (e) => e.preventDefault());

el<HTMLButtonElement>('choose').addEventListener('click', (e) => {
	e.stopPropagation();
	picker.click();
});
el<HTMLButtonElement>('choose-folder').addEventListener('click', (e) => {
	e.stopPropagation();
	folderPicker.click();
});
noSpeech.addEventListener('change', render);
convertButton.addEventListener('click', convert);
saveButton.addEventListener('click', () => void saveToFolder());
resetButton.addEventListener('click', reset);
themeButton.addEventListener('click', () => {
	applyTheme(THEME_CYCLE[(THEME_CYCLE.indexOf(theme) + 1) % THEME_CYCLE.length]);
});

applyTheme(theme);
render();
