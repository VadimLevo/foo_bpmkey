#pragma once
#include <foobar2000/SDK/foobar2000.h>

// Tag Settings
extern cfg_string cfg_tag_bpm;
extern cfg_string cfg_tag_key;
extern cfg_bool   cfg_auto_save;

// BPM Settings (KissFFT DSP Pipeline)
extern cfg_int    cfg_bpm_min;
extern cfg_int    cfg_bpm_max;
extern cfg_int    cfg_bpm_round;
extern cfg_bool   cfg_bpm_range_enabled;
extern cfg_int    cfg_bpm_start_pct;
extern cfg_int    cfg_bpm_end_pct;
extern cfg_bool   cfg_bpm_lpf_enabled;
extern cfg_int    cfg_bpm_lpf_cutoff;

// Max Audio Analysis Time Limit
extern cfg_bool   cfg_bpm_max_time_enabled;
extern cfg_uint   cfg_bpm_max_time_val;

// Multi-Segment & Interpolation Analysis
extern cfg_int    cfg_bpm_sample_time;
extern cfg_int    cfg_bpm_sample_count;
extern cfg_int    cfg_bpm_candidate_mode;
extern cfg_bool   cfg_bpm_interpolate;

// Advanced KissFFT DSP Parameters
extern cfg_int    cfg_bpm_fft_size;
extern cfg_int    cfg_bpm_hop_size;
extern cfg_int    cfg_bpm_window_type;

// Auto-correct octave errors
extern cfg_bool   cfg_bpm_auto_correct;

// Key Settings (libkeyfinder)
extern cfg_int    cfg_key_fft;
extern cfg_int    cfg_key_profile;
extern cfg_bool   cfg_key_fast;

// Window geometry
extern cfg_string cfg_dialog_geometry;

// Default Values
#define DEFAULT_TAG_BPM "BPM"
#define DEFAULT_TAG_KEY "INITIALKEY"
#define DEFAULT_AUTO_SAVE false

#define DEFAULT_BPM_MIN 65
#define DEFAULT_BPM_MAX 215
#define DEFAULT_BPM_ROUND 0
#define DEFAULT_BPM_RANGE_ENABLED true
#define DEFAULT_BPM_START_PCT 20
#define DEFAULT_BPM_END_PCT 80
#define DEFAULT_BPM_LPF_ENABLED false
#define DEFAULT_BPM_LPF_CUTOFF 250

#define DEFAULT_BPM_MAX_TIME_ENABLED false
#define DEFAULT_BPM_MAX_TIME_VAL 150

#define DEFAULT_BPM_SAMPLE_TIME 15
#define DEFAULT_BPM_SAMPLE_COUNT 15
#define DEFAULT_BPM_CANDIDATE_MODE 0
#define DEFAULT_BPM_INTERPOLATE true

#define DEFAULT_BPM_FFT_SIZE 2    // 4096
#define DEFAULT_BPM_HOP_SIZE 1    // 512
#define DEFAULT_BPM_WINDOW 0      // Hann
#define DEFAULT_BPM_DOWNSAMPLE 1  // 22050 Hz

#define DEFAULT_BPM_AUTO_CORRECT true

#define DEFAULT_KEY_FFT 1
#define DEFAULT_KEY_PROFILE 0
#define DEFAULT_KEY_FAST true

// Helper functions for converting config indices to actual values
static inline int get_fft_size_from_index(int index) {
    static const int sizes[] = { 1024, 2048, 4096, 8192 };
    return (index >= 0 && index < 4) ? sizes[index] : 2048;
}

static inline int get_hop_size_from_index(int index) {
    static const int sizes[] = { 256, 512, 1024 };
    return (index >= 0 && index < 3) ? sizes[index] : 512;
}

static inline int get_downsample_rate_from_index(int index) {
    static const int rates[] = { 0, 22050, 11025 };
    return (index >= 0 && index < 3) ? rates[index] : 0;
}