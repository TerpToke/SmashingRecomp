// smashing_gpu.h -- which GPU Smashing runs on. See smashing_gpu.cpp.
#pragma once

// Saves the player's choice (SMASHING_GPU_*) and hands it to Windows and the
// drivers at once; it takes effect the next time Smashing starts.
void smashing_gpu_set_choice(int choice);

// 1 when the saved choice differs from the one this session started with.
int smashing_gpu_restart_pending(void);

// The GPU drawing the game (OpenGL's renderer string), "" until known. Call on
// the thread that has the game's GL context current (the HUD draw does).
const char *smashing_gpu_name(void);
