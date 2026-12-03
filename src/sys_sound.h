/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* sys_sound.h: the Atari's sound (sys_sound.c), as sys_atari.c starts,
 * ends and serves it; the engine's calls are in sys.h */

#ifndef STREGONE_SYS_SOUND_H
#define STREGONE_SYS_SOUND_H

/* after STDL_Init, and before STDL_Quit */
void sys_sound_init(void);
void sys_sound_quit(void);

/* the clips' next bytes read, where their buffers have room: often,
 * from the main loop */
void sys_sound_service(void);

/* the profile's line: what the mixer mixed since the last */
void sys_sound_profile(void);

#endif /* STREGONE_SYS_SOUND_H */
