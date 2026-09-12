#pragma once

#define kiss_fft_scalar double
#include <foobar2000/SDK/foobar2000.h>
#include <vector>
#include <cmath>
#include <algorithm>
#include <memory>
#include "bpm_fft.h"

// Класс-накопитель моно-семплов, использующий алгоритм foo_bpm
// (STFT -> spectral flux -> median peak picking -> comb filter)
class FooBpmDetector {
public:
    FooBpmDetector(unsigned sample_rate);
    ~FooBpmDetector();

    void addSamples(const float* samples, size_t count);
    // Прямая версия — без промежуточной конвертации float<->double.
    // Используется, когда исходные семплы уже в double (например, из mono_samples).
    void addSamplesDouble(const double* samples, size_t count);

    float getBpm(double min_bpm = 75.0, double max_bpm = 195.0);
    void reset();

    void setPrecision(double tempo_inc);
    void setInterpolateFlux(bool interpolate);
    void setWindowType(int type);
    void setFftWindowSize(int size);
    void setFftWindowSlide(int slide);

private:
    int m_fft_window_size;
    int m_fft_window_slide;
    int m_window_type;

    double m_tempo_inc;
    bool m_interpolate_flux;

    unsigned m_sample_rate;
    std::vector<double> m_audio_buffer;

    void calc_stft(double**& stft, int& num_fft_windows, int& fft_bin_size, double& seconds_in_fft);
    void calc_spectral_flux(double** stft, int num_fft_windows, int fft_bin_size, std::vector<double>& spectral_flux);
    void pick_peaks(const std::vector<double>& spectral_flux, std::vector<double>& peaks, int median_window_size);
    double calc_bpm(const std::vector<double>& spectral_flux,
        const std::vector<double>& peaks,
        int num_fft_windows,
        double seconds_in_fft,
        double min_bpm,
        double max_bpm,
        bool do_peak_picking);
};