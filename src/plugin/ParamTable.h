#pragma once
// Tabla única de parámetros. Los IDs (primera columna) nunca se renombran: romperían los proyectos guardados.
// Columnas: id, nombre, tipo (F decimal, I entero, B interruptor), mín, máx, defecto, curva, paso, sufijo, modulable

#define RDW_PARAMS(X) \
    X(master, "Master", 'F', 0.0f, 1.0f, 0.75f, 1.0f, 0.0f, "", true) \
    X(glide_ms, "Glide", 'F', 0.0f, 500.0f, 35.0f, 0.4f, 0.01f, " ms", false) \
    X(legato, "Legato", 'B', 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(oscA_pos, "Osc A Posición", 'F', 0.0f, 1.0f, 0.45f, 1.0f, 0.0f, "", true) \
    X(oscA_level, "Osc A Nivel", 'F', 0.0f, 1.0f, 0.8f, 1.0f, 0.0f, "", true) \
    X(oscA_voices, "Osc A Voces", 'I', 1.0f, 7.0f, 3.0f, 1.0f, 1.0f, "", false) \
    X(oscA_detune, "Osc A Detune", 'F', 0.0f, 1.0f, 0.22f, 1.0f, 0.0f, "", true) \
    X(oscA_blend, "Osc A Blend", 'F', 0.0f, 1.0f, 0.7f, 1.0f, 0.0f, "", true) \
    X(oscA_oct, "Osc A Octava", 'I', -4.0f, 4.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(oscA_semi, "Osc A Semitonos", 'I', -12.0f, 12.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(oscA_fine, "Osc A Fino", 'F', -100.0f, 100.0f, 0.0f, 1.0f, 0.01f, " ct", false) \
    X(oscA_phase, "Osc A Fase", 'F', 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, "", false) \
    X(oscA_rand, "Osc A Rand", 'F', 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, "", false) \
    X(oscB_pos, "Osc B Posición", 'F', 0.0f, 1.0f, 0.3f, 1.0f, 0.0f, "", true) \
    X(oscB_level, "Osc B Nivel", 'F', 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, "", true) \
    X(oscB_voices, "Osc B Voces", 'I', 1.0f, 7.0f, 1.0f, 1.0f, 1.0f, "", false) \
    X(oscB_detune, "Osc B Detune", 'F', 0.0f, 1.0f, 0.22f, 1.0f, 0.0f, "", true) \
    X(oscB_blend, "Osc B Blend", 'F', 0.0f, 1.0f, 0.7f, 1.0f, 0.0f, "", true) \
    X(oscB_oct, "Osc B Octava", 'I', -4.0f, 4.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(oscB_semi, "Osc B Semitonos", 'I', -12.0f, 12.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(oscB_fine, "Osc B Fino", 'F', -100.0f, 100.0f, 0.0f, 1.0f, 0.01f, " ct", false) \
    X(oscB_phase, "Osc B Fase", 'F', 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, "", false) \
    X(oscB_rand, "Osc B Rand", 'F', 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, "", false) \
    X(oscA_warp1, "Osc A Warp 1", 'F', 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, "", true) \
    X(oscA_warp2, "Osc A Warp 2", 'F', 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, "", true) \
    X(oscB_warp1, "Osc B Warp 1", 'F', 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, "", true) \
    X(oscB_warp2, "Osc B Warp 2", 'F', 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, "", true) \
    X(sub_level, "Sub Nivel", 'F', 0.0f, 1.0f, 0.7f, 1.0f, 0.0f, "", true) \
    X(sub_oct, "Sub Octava", 'I', 1.0f, 2.0f, 1.0f, 1.0f, 1.0f, "", false) \
    X(noise_level, "Ruido Nivel", 'F', 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, "", true) \
    X(noise_tone, "Ruido Tono", 'F', 0.0f, 1.0f, 0.6f, 1.0f, 0.0f, "", true) \
    X(mix_pan_a, "Osc A Pan", 'F', -1.0f, 1.0f, 0.0f, 1.0f, 0.0f, "", true) \
    X(mix_pan_b, "Osc B Pan", 'F', -1.0f, 1.0f, 0.0f, 1.0f, 0.0f, "", true) \
    X(mix_pan_sub, "Sub Pan", 'F', -1.0f, 1.0f, 0.0f, 1.0f, 0.0f, "", true) \
    X(mix_pan_noise, "Ruido Pan", 'F', -1.0f, 1.0f, 0.0f, 1.0f, 0.0f, "", true) \
    X(mix_mute_a, "Osc A Mute", 'B', 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(mix_mute_b, "Osc B Mute", 'B', 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(mix_mute_sub, "Sub Mute", 'B', 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(mix_mute_noise, "Ruido Mute", 'B', 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(flt1_on, "Filtro 1 Activo", 'B', 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(flt1_type, "Filtro 1 Tipo", 'I', 0.0f, 4.0f, 1.0f, 1.0f, 1.0f, "", false) \
    X(flt1_cutoff, "Filtro 1 Corte", 'F', 20.0f, 20000.0f, 20000.0f, 0.3f, 0.0f, "", true) \
    X(flt1_res, "Filtro 1 Resonancia", 'F', 0.0f, 1.0f, 0.2f, 1.0f, 0.0f, "", true) \
    X(flt1_drive, "Filtro 1 Drive", 'F', 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, "", true) \
    X(flt1_mix, "Filtro 1 Mezcla", 'F', 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, "", true) \
    X(flt1_vowel, "Filtro 1 Vocal", 'F', 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, "", true) \
    X(flt2_on, "Filtro 2 Activo", 'B', 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(flt2_type, "Filtro 2 Tipo", 'I', 0.0f, 4.0f, 1.0f, 1.0f, 1.0f, "", false) \
    X(flt2_cutoff, "Filtro 2 Corte", 'F', 20.0f, 20000.0f, 20000.0f, 0.3f, 0.0f, "", true) \
    X(flt2_res, "Filtro 2 Resonancia", 'F', 0.0f, 1.0f, 0.2f, 1.0f, 0.0f, "", true) \
    X(flt2_drive, "Filtro 2 Drive", 'F', 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, "", true) \
    X(flt2_mix, "Filtro 2 Mezcla", 'F', 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, "", true) \
    X(flt2_vowel, "Filtro 2 Vocal", 'F', 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, "", true) \
    X(flt_parallel, "Filtros en paralelo", 'B', 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(sub_direct, "Sub directo", 'B', 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(amp_attack_ms, "Ataque", 'F', 0.0f, 200.0f, 0.0f, 0.4f, 0.01f, " ms", false) \
    X(amp_decay_ms, "Decay", 'F', 5.0f, 2000.0f, 120.0f, 0.4f, 0.01f, " ms", false) \
    X(amp_sustain, "Sustain", 'F', 0.0f, 1.0f, 0.7f, 1.0f, 0.0f, "", false) \
    X(amp_release_ms, "Release", 'F', 5.0f, 2000.0f, 40.0f, 0.4f, 0.01f, " ms", false) \
    X(menv_attack_ms, "Env Mod Ataque", 'F', 0.0f, 2000.0f, 5.0f, 0.4f, 0.01f, " ms", false) \
    X(menv_decay_ms, "Env Mod Decay", 'F', 5.0f, 4000.0f, 300.0f, 0.4f, 0.01f, " ms", false) \
    X(menv_sustain, "Env Mod Sustain", 'F', 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, "", false) \
    X(menv_release_ms, "Env Mod Release", 'F', 5.0f, 4000.0f, 200.0f, 0.4f, 0.01f, " ms", false) \
    X(macro1, "Macro 1", 'F', 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, "", false) \
    X(macro2, "Macro 2", 'F', 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, "", false) \
    X(lfo1_rate, "LFO 1 Rate", 'F', 0.05f, 30.0f, 2.0f, 0.4f, 0.0f, "", false) \
    X(lfo1_sync, "LFO 1 Sync", 'B', 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, "", false) \
    X(lfo1_div, "LFO 1 División", 'I', 0.0f, 5.0f, 2.0f, 1.0f, 1.0f, "", false) \
    X(lfo1_dot, "LFO 1 Punteado", 'B', 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(lfo1_trip, "LFO 1 Tresillo", 'B', 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(lfo1_mode, "LFO 1 Modo", 'I', 0.0f, 2.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(lfo1_rise_ms, "LFO 1 Rise", 'F', 0.0f, 2000.0f, 0.0f, 0.4f, 0.0f, "", false) \
    X(lfo1_delay_ms, "LFO 1 Delay", 'F', 0.0f, 2000.0f, 0.0f, 0.4f, 0.0f, "", false) \
    X(lfo1_smooth, "LFO 1 Smooth", 'F', 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, "", false) \
    X(lfo2_rate, "LFO 2 Rate", 'F', 0.05f, 30.0f, 2.0f, 0.4f, 0.0f, "", false) \
    X(lfo2_sync, "LFO 2 Sync", 'B', 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, "", false) \
    X(lfo2_div, "LFO 2 División", 'I', 0.0f, 5.0f, 3.0f, 1.0f, 1.0f, "", false) \
    X(lfo2_dot, "LFO 2 Punteado", 'B', 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(lfo2_trip, "LFO 2 Tresillo", 'B', 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(lfo2_mode, "LFO 2 Modo", 'I', 0.0f, 2.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(lfo2_rise_ms, "LFO 2 Rise", 'F', 0.0f, 2000.0f, 0.0f, 0.4f, 0.0f, "", false) \
    X(lfo2_delay_ms, "LFO 2 Delay", 'F', 0.0f, 2000.0f, 0.0f, 0.4f, 0.0f, "", false) \
    X(lfo2_smooth, "LFO 2 Smooth", 'F', 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, "", false) \
    X(lfo3_rate, "LFO 3 Rate", 'F', 0.05f, 30.0f, 2.0f, 0.4f, 0.0f, "", false) \
    X(lfo3_sync, "LFO 3 Sync", 'B', 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, "", false) \
    X(lfo3_div, "LFO 3 División", 'I', 0.0f, 5.0f, 4.0f, 1.0f, 1.0f, "", false) \
    X(lfo3_dot, "LFO 3 Punteado", 'B', 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(lfo3_trip, "LFO 3 Tresillo", 'B', 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(lfo3_mode, "LFO 3 Modo", 'I', 0.0f, 2.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(lfo3_rise_ms, "LFO 3 Rise", 'F', 0.0f, 2000.0f, 0.0f, 0.4f, 0.0f, "", false) \
    X(lfo3_delay_ms, "LFO 3 Delay", 'F', 0.0f, 2000.0f, 0.0f, 0.4f, 0.0f, "", false) \
    X(lfo3_smooth, "LFO 3 Smooth", 'F', 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, "", false) \
    X(fx_dist_on, "Distorsión Activo", 'B', 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(fx_dist_mode, "Distorsión Modo", 'I', 0.0f, 2.0f, 1.0f, 1.0f, 1.0f, "", false) \
    X(fx_dist_drive, "Distorsión Drive", 'F', 0.0f, 1.0f, 0.3f, 1.0f, 0.0f, "", true) \
    X(fx_dist_mix, "Distorsión Mezcla", 'F', 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, "", true) \
    X(fx_ott_on, "OTT Activo", 'B', 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(fx_ott_depth, "OTT Depth", 'F', 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, "", true) \
    X(fx_ott_time, "OTT Time", 'F', 0.0f, 1.0f, 0.5f, 1.0f, 0.0f, "", true) \
    X(fx_ott_mix, "OTT Mezcla", 'F', 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, "", true) \
    X(fx_eq_on, "EQ Activo", 'B', 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(fx_eq_low, "EQ Graves", 'F', -12.0f, 12.0f, 0.0f, 1.0f, 0.0f, "", true) \
    X(fx_eq_mid, "EQ Medios", 'F', -12.0f, 12.0f, 0.0f, 1.0f, 0.0f, "", true) \
    X(fx_eq_midfreq, "EQ Frecuencia medios", 'F', 100.0f, 8000.0f, 1000.0f, 0.4f, 0.0f, "", true) \
    X(fx_eq_high, "EQ Agudos", 'F', -12.0f, 12.0f, 0.0f, 1.0f, 0.0f, "", true) \
    X(fx_flt_on, "Filtro FX Activo", 'B', 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(fx_flt_type, "Filtro FX Tipo", 'I', 0.0f, 4.0f, 1.0f, 1.0f, 1.0f, "", false) \
    X(fx_flt_cutoff, "Filtro FX Corte", 'F', 20.0f, 20000.0f, 8000.0f, 0.3f, 0.0f, "", true) \
    X(fx_flt_res, "Filtro FX Resonancia", 'F', 0.0f, 1.0f, 0.2f, 1.0f, 0.0f, "", true) \
    X(fx_flt_mix, "Filtro FX Mezcla", 'F', 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, "", true) \
    X(fx_shift_on, "Shift Activo", 'B', 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(fx_shift_hz, "Shift Hz", 'F', -1000.0f, 1000.0f, 0.0f, 1.0f, 0.0f, "", true) \
    X(fx_shift_mix, "Shift Mezcla", 'F', 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, "", true) \
    X(fx_chorus_on, "Chorus Activo", 'B', 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(fx_chorus_rate, "Chorus Rate", 'F', 0.0f, 1.0f, 0.6f, 1.0f, 0.0f, "", true) \
    X(fx_chorus_depth, "Chorus Depth", 'F', 0.0f, 1.0f, 0.5f, 1.0f, 0.0f, "", true) \
    X(fx_chorus_mix, "Chorus Mezcla", 'F', 0.0f, 1.0f, 0.5f, 1.0f, 0.0f, "", true) \
    X(fx_flanger_on, "Flanger Activo", 'B', 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(fx_flanger_rate, "Flanger Rate", 'F', 0.0f, 1.0f, 0.3f, 1.0f, 0.0f, "", true) \
    X(fx_flanger_depth, "Flanger Depth", 'F', 0.0f, 1.0f, 0.6f, 1.0f, 0.0f, "", true) \
    X(fx_flanger_fb, "Flanger Feedback", 'F', 0.0f, 1.0f, 0.5f, 1.0f, 0.0f, "", true) \
    X(fx_flanger_mix, "Flanger Mezcla", 'F', 0.0f, 1.0f, 0.5f, 1.0f, 0.0f, "", true) \
    X(fx_phaser_on, "Phaser Activo", 'B', 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(fx_phaser_rate, "Phaser Rate", 'F', 0.0f, 1.0f, 0.4f, 1.0f, 0.0f, "", true) \
    X(fx_phaser_depth, "Phaser Depth", 'F', 0.0f, 1.0f, 0.7f, 1.0f, 0.0f, "", true) \
    X(fx_phaser_fb, "Phaser Feedback", 'F', 0.0f, 1.0f, 0.4f, 1.0f, 0.0f, "", true) \
    X(fx_phaser_mix, "Phaser Mezcla", 'F', 0.0f, 1.0f, 0.5f, 1.0f, 0.0f, "", true) \
    X(fx_delay_on, "Delay Activo", 'B', 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(fx_delay_div, "Delay Tiempo", 'I', 0.0f, 6.0f, 3.0f, 1.0f, 1.0f, "", false) \
    X(fx_delay_fb, "Delay Feedback", 'F', 0.0f, 1.0f, 0.4f, 1.0f, 0.0f, "", true) \
    X(fx_delay_mix, "Delay Mezcla", 'F', 0.0f, 1.0f, 0.3f, 1.0f, 0.0f, "", true) \
    X(fx_delay_ping, "Delay Ping-pong", 'B', 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(fx_reverb_on, "Reverb Activo", 'B', 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(fx_reverb_size, "Reverb Tamaño", 'F', 0.0f, 1.0f, 0.5f, 1.0f, 0.0f, "", true) \
    X(fx_reverb_damp, "Reverb Damp", 'F', 0.0f, 1.0f, 0.5f, 1.0f, 0.0f, "", true) \
    X(fx_reverb_mix, "Reverb Mezcla", 'F', 0.0f, 1.0f, 0.25f, 1.0f, 0.0f, "", true) \
    X(oscA_table, "Osc A Tabla", 'I', 0.0f, 27.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(oscB_table, "Osc B Tabla", 'I', 0.0f, 27.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(fx_ott_up, "OTT Up", 'F', 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, "", true) \
    X(fx_ott_down, "OTT Down", 'F', 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, "", true) \
    X(fx_ott_out, "OTT Salida", 'F', -12.0f, 12.0f, 0.0f, 1.0f, 0.0f, "", true) \
    X(fx_ott_thresh, "OTT Umbral", 'F', 0.0f, 1.0f, 0.5f, 1.0f, 0.0f, "", true) \
    X(fx_ott_atk, "OTT Ataque", 'F', 0.1f, 100.0f, 1.0f, 0.4f, 0.01f, " ms", false) \
    X(fx_ott_rel, "OTT Release", 'F', 5.0f, 1000.0f, 50.0f, 0.4f, 0.1f, " ms", false) \
    X(fx_ott_multi, "OTT Multibanda", 'B', 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, "", false) \
    X(oscA_stereo, "Osc A Estéreo", 'F', 0.0f, 1.0f, 0.6f, 1.0f, 0.0f, "", true) \
    X(oscB_stereo, "Osc B Estéreo", 'F', 0.0f, 1.0f, 0.6f, 1.0f, 0.0f, "", true) \
    X(fx_ott_xlow, "OTT Cruce graves", 'F', 40.0f, 400.0f, 88.3f, 0.5f, 0.1f, " Hz", false) \
    X(fx_ott_xhigh, "OTT Cruce agudos", 'F', 800.0f, 9000.0f, 2500.0f, 0.5f, 1.0f, " Hz", false) \
    X(fx_ott_in, "OTT Entrada", 'F', -12.0f, 24.0f, 5.2f, 1.0f, 0.1f, " dB", true) \
    X(lfo1_anchor, "LFO 1 Anclar", 'B', 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, "", false) \
    X(lfo2_anchor, "LFO 2 Anclar", 'B', 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, "", false) \
    X(lfo3_anchor, "LFO 3 Anclar", 'B', 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, "", false) \
    X(sub_shape, "Sub Forma", 'I', 0.0f, 7.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(lfo1_phase, "LFO 1 Fase", 'F', 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, "", false) \
    X(lfo2_phase, "LFO 2 Fase", 'F', 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, "", false) \
    X(lfo3_phase, "LFO 3 Fase", 'F', 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, "", false) \
    X(sub_dry, "Sub limpio", 'B', 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(sub_rb_on, "Sub RBass", 'B', 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(sub_rb_freq, "Sub RBass Freq", 'F', 20.0f, 500.0f, 60.0f, 0.4f, 1.0f, " Hz", false) \
    X(sub_rb_int, "Sub RBass Intensidad", 'F', -24.0f, 12.0f, 0.0f, 1.0f, 0.1f, " dB", false) \
    X(sub_rb_orig, "Sub RBass Original", 'B', 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, "", false) \
    X(sub_rb_gain, "Sub RBass Salida", 'F', -12.0f, 12.0f, 0.0f, 1.0f, 0.1f, " dB", false) \
    X(oscA_fm, "Osc A FM (desde B)", 'F', 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, "", true) \
    X(oscB_fm, "Osc B FM (desde A)", 'F', 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, "", true) \
    X(mix_vol_a, "Osc A Volumen", 'F', -60.0f, 6.0f, 0.0f, 1.0f, 0.1f, " dB", false) \
    X(mix_vol_b, "Osc B Volumen", 'F', -60.0f, 6.0f, 0.0f, 1.0f, 0.1f, " dB", false) \
    X(mix_vol_sub, "Sub Volumen", 'F', -60.0f, 6.0f, 0.0f, 1.0f, 0.1f, " dB", false) \
    X(mix_vol_noise, "Ruido Volumen", 'F', -60.0f, 6.0f, 0.0f, 1.0f, 0.1f, " dB", false) \
    X(sub_octave, "Sub Octava (desplazamiento)", 'I', -5.0f, 3.0f, -1.0f, 1.0f, 1.0f, "", false) \
    X(fx_reverb_decay, "Reverb Decay", 'F', 0.0f, 1.0f, 0.45f, 1.0f, 0.0f, "", false) \
    X(fx_reverb_pre, "Reverb Predelay", 'F', 0.0f, 1.0f, 0.1f, 1.0f, 0.0f, "", false) \
    X(fx_reverb_diff, "Reverb Difusion", 'F', 0.0f, 1.0f, 0.7f, 1.0f, 0.0f, "", false) \
    X(fx_reverb_mod, "Reverb Modulacion", 'F', 0.0f, 1.0f, 0.3f, 1.0f, 0.0f, "", false) \
    X(oscA_pitch, "Osc A Pitch (mod)", 'F', -24.0f, 24.0f, 0.0f, 1.0f, 0.01f, " st", true) \
    X(oscB_pitch, "Osc B Pitch (mod)", 'F', -24.0f, 24.0f, 0.0f, 1.0f, 0.01f, " st", true) \
    X(noise_type, "Ruido Tipo", 'I', 0.0f, 7.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(fx_mb_on, "Multibanda Activo", 'B', 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(fx_mb_mode, "Multibanda Modo", 'I', 0.0f, 2.0f, 1.0f, 1.0f, 1.0f, "", false) \
    X(fx_mb_low, "Multibanda Graves", 'F', 0.0f, 1.0f, 0.2f, 1.0f, 0.0f, "", true) \
    X(fx_mb_mid, "Multibanda Medios", 'F', 0.0f, 1.0f, 0.5f, 1.0f, 0.0f, "", true) \
    X(fx_mb_high, "Multibanda Agudos", 'F', 0.0f, 1.0f, 0.4f, 1.0f, 0.0f, "", true) \
    X(fx_mb_xlow, "Multibanda Cruce graves", 'F', 40.0f, 400.0f, 150.0f, 0.5f, 1.0f, " Hz", false) \
    X(fx_mb_xhigh, "Multibanda Cruce agudos", 'F', 800.0f, 8000.0f, 2500.0f, 0.5f, 1.0f, " Hz", false) \
    X(fx_mb_mix, "Multibanda Mezcla", 'F', 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, "", true) \
    X(fx_crush_on, "Crusher Activo", 'B', 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(fx_crush_bits, "Crusher Bits", 'F', 1.0f, 16.0f, 8.0f, 1.0f, 0.01f, " bit", true) \
    X(fx_crush_rate, "Crusher Rate", 'F', 0.0f, 1.0f, 0.2f, 1.0f, 0.0f, "", true) \
    X(fx_crush_mix, "Crusher Mezcla", 'F', 0.0f, 1.0f, 0.5f, 1.0f, 0.0f, "", true) \
    X(fx_clip_on, "Clipper Activo", 'B', 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(fx_clip_drive, "Clipper Drive", 'F', 0.0f, 1.0f, 0.4f, 1.0f, 0.0f, "", true) \
    X(fx_clip_ceil, "Clipper Techo", 'F', -12.0f, 0.0f, -1.0f, 1.0f, 0.1f, " dB", true) \
    X(fx_clip_type, "Clipper Tipo", 'I', 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(fx_clip_mix, "Clipper Mezcla", 'F', 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, "", true) \
    X(shot_level, "Disparo Nivel", 'F', 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, "", true) \
    X(shot_drop, "Disparo Caida", 'F', 0.0f, 6.0f, 3.0f, 1.0f, 0.01f, " oct", true) \
    X(shot_time, "Disparo Tiempo", 'F', 3.0f, 300.0f, 45.0f, 0.4f, 0.1f, " ms", false) \
    X(shot_body, "Disparo Cuerpo", 'F', 20.0f, 600.0f, 140.0f, 0.4f, 1.0f, " ms", false) \
    X(shot_click, "Disparo Click", 'F', 0.0f, 1.0f, 0.35f, 1.0f, 0.0f, "", true) \
    X(shot_hard, "Disparo Dureza", 'F', 0.0f, 1.0f, 0.5f, 1.0f, 0.0f, "", true) \
    X(shot_oct, "Disparo Octava", 'I', -3.0f, 2.0f, 0.0f, 1.0f, 1.0f, "", false) \
    X(shot_clicktime, "Disparo Click duracion", 'F', 1.0f, 300.0f, 25.0f, 0.4f, 0.1f, " ms", false) \
    X(sub_pitch, "Sub Pitch (mod)", 'F', -24.0f, 24.0f, 0.0f, 1.0f, 0.01f, " st", true)
