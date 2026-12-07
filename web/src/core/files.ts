// Copyright (C) 2026 Neil Rackett
// SPDX-License-Identifier: GPL-3.0-or-later
//
// What was dropped or chosen, as the paths the converter is given: a
// folder's files below it, so that the Amiga's disk images in a folder
// dropped whole are where convert.py looks for them, at the top.

/**
 * PATHS (as a dropped folder's entries give them, "/Simon1/SIMON.GME",
 * or a chosen folder's, "Simon1/SIMON.GME") with the folder they all
 * share at the top taken off. Files dropped on their own keep their names.
 */
export function belowFolder(paths: string[]): string[] {
	const parts = paths.map((p) => p.split('/').filter((s) => s !== ''));
	const top = parts[0]?.[0];
	const shared = parts.length > 0 && parts.every((p) => p.length > 1 && p[0] === top);
	return parts.map((p) => (shared ? p.slice(1) : p).join('/'));
}

/** Files nobody needs, which a Mac or Windows leaves in folders. */
export function isJunk(path: string): boolean {
	const name = path.slice(path.lastIndexOf('/') + 1).toLowerCase();
	return name === '.ds_store' || name === 'thumbs.db' || name === 'desktop.ini' || name.startsWith('._');
}
