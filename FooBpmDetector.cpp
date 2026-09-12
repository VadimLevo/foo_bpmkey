#include "FooBpmDetector.h"
#include "kiss_fft.h"
#include <cstring>
#include <cstdio>
#include <algorithm>

static double window_hamming_d(double sample_num, double fft_window_size) {
    return (0.54 - 0.46 * cos((2 * 3.14159265358979323846 * sample_num) / (fft_window_size - 1)));
}
static double window_hanning_d(double sample_num, double fft_window_size) {
    return (0.5 * (1 - cos((2 * 3.14159265358979323846 * sample_num) / (fft_window_size - 1))));
}
static double window_gauss_d(double sample_num, double fft_window_size) {
    return pow(2.71828182845904523536, (-0.5 * pow((((sample_num - (fft_window_size - 1)) / 2) / ((0.4 * (fft_window_size - 1) / 2))), 2)));
}

FooBpmDetector::FooBpmDetector(unsigned sample_rate)
    : m_sample_rate(sample_rate)
    , m_fft_window_size(2048)
    , m_fft_window_slide(-1)
    , m_window_type(0)
    , m_tempo_inc(0.01)
    , m_interpolate_flux(true)
{
}

FooBpmDetector::~FooBpmDetector() {
}

void FooBpmDetector::reset() {
    m_audio_buffer.clear();
}

void FooBpmDetector::setPrecision(double tempo_inc) { m_tempo_inc = tempo_inc; }
void FooBpmDetector::setInterpolateFlux(bool interpolate) { m_interpolate_flux = interpolate; }
void FooBpmDetector::setWindowType(int type) { m_window_type = type; }
void FooBpmDetector::setFftWindowSize(int size) { m_fft_window_size = size; }
void FooBpmDetector::setFftWindowSlide(int slide) { m_fft_window_slide = slide; }

void FooBpmDetector::addSamples(const float* samples, size_t count) {
    m_audio_buffer.reserve(m_audio_buffer.size() + count);
    for (size_t i = 0; i < count; i++) {
        m_audio_buffer.push_back(static_cast<double>(samples[i]));
    }
}

// Прямая версия — без промежуточной конвертации float<->double.
void FooBpmDetector::addSamplesDouble(const double* samples, size_t count) {
    m_audio_buffer.reserve(m_audio_buffer.size() + count);
    m_audio_buffer.insert(m_audio_buffer.end(), samples, samples + count);
}

float FooBpmDetector::getBpm(double min_bpm, double max_bpm) {
    if (m_audio_buffer.size() < (size_t)m_fft_window_size * 2) return 0.0f;
    if (min_bpm >= max_bpm || min_bpm <= 0) return 0.0f;

    double** stft = nullptr;
    int num_fft_windows = 0;
    int fft_bin_size = 0;
    double seconds_in_fft = 0.0;

    calc_stft(stft, num_fft_windows, fft_bin_size, seconds_in_fft);

    if (num_fft_windows < 10 || !stft) {
        if (stft) {
            for (int i = 0; i < num_fft_windows; i++) delete[] stft[i];
            delete[] stft;
        }
        return 0.0f;
    }

    std::vector<double> spectral_flux;
    calc_spectral_flux(stft, num_fft_windows, fft_bin_size, spectral_flux);

    int median_window_size = m_fft_window_size / 25;
    if (median_window_size < 3) median_window_size = 3;
    std::vector<double> peaks;
    pick_peaks(spectral_flux, peaks, median_window_size);

    double bpm = calc_bpm(spectral_flux, peaks, num_fft_windows, seconds_in_fft,
        min_bpm, max_bpm, true);

    for (int i = 0; i < num_fft_windows; i++) delete[] stft[i];
    delete[] stft;

    return static_cast<float>(bpm);
}

void FooBpmDetector::calc_stft(double**& stft, int& num_fft_windows, int& fft_bin_size, double& seconds_in_fft) {
    int slide = m_fft_window_slide;
    if (slide <= 0) {
        slide = m_sample_rate / 100;
        if (slide < 1) slide = 1;
    }

    int win_size = m_fft_window_size;
    int buffer_size = (int)m_audio_buffer.size();

    if (buffer_size < win_size) {
        stft = nullptr;
        num_fft_windows = 0;
        fft_bin_size = 0;
        seconds_in_fft = 0.0;
        return;
    }

    num_fft_windows = (buffer_size - win_size) / slide + 1;
    fft_bin_size = win_size / 2 + 1;
    seconds_in_fft = (double)(slide * (num_fft_windows - 1) + win_size) / (double)m_sample_rate;

    stft = new double* [num_fft_windows];

    bpm_fft::ptr m_fft = bpm_fft::g_create();
    m_fft->create_plan(win_size);

    double* fft_in = m_fft->get_input_buffer();
    double* fft_out = m_fft->get_output_buffer();

    if (!fft_in || !fft_out) {
        console::print("FooBpm: ERROR fft buffers are NULL");
        for (int i = 0; i < num_fft_windows; i++) stft[i] = nullptr;
        return;
    }

    // ===== ПРАВКА 2: предрасчёт оконной функции один раз =====
    std::vector<double> window(win_size, 1.0);
    switch (m_window_type) {
    case 0:
        for (int s = 0; s < win_size; s++) window[s] = window_hamming_d(s, win_size);
        break;
    case 1:
        for (int s = 0; s < win_size; s++) window[s] = window_hanning_d(s, win_size);
        break;
    case 2:
        for (int s = 0; s < win_size; s++) window[s] = window_gauss_d(s, win_size);
        break;
    case 3:
    default:
        // Rectangular — окно уже единицы
        break;
    }

    for (int fft_window = 0; fft_window < num_fft_windows; fft_window++) {
        int offset = fft_window * slide;

        for (int s = 0; s < win_size; s++) {
            fft_in[s] = m_audio_buffer[offset + s] * window[s];
        }

        m_fft->execute_plan();

        stft[fft_window] = new double[fft_bin_size];
        for (int fft_bin = 0; fft_bin < fft_bin_size; fft_bin++) {
            double real = fft_out[fft_bin];
            double imag = 0.0;
            if (fft_bin > 0 && fft_bin < fft_bin_size - 1) {
                imag = fft_out[win_size - fft_bin];
            }
            stft[fft_window][fft_bin] = sqrt(real * real + imag * imag);
        }
    }

    m_fft->destroy_plan();
}

void FooBpmDetector::calc_spectral_flux(double** stft, int num_fft_windows, int fft_bin_size, std::vector<double>& spectral_flux) {
    if (num_fft_windows <= 1) { spectral_flux.clear(); return; }
    spectral_flux.assign(num_fft_windows - 1, 0.0);
    for (int fft_window = 1; fft_window < num_fft_windows; fft_window++) {
        double flux = 0.0;
        for (int fft_bin = 0; fft_bin < fft_bin_size; fft_bin++) {
            double diff = stft[fft_window][fft_bin] - stft[fft_window - 1][fft_bin];
            if (diff > 0.0) flux += diff * diff * fft_bin;
        }
        spectral_flux[fft_window - 1] = flux;
    }
}

// ===== ПРАВКА 1: std::nth_element вместо bubble_sort_d =====
void FooBpmDetector::pick_peaks(const std::vector<double>& spectral_flux, std::vector<double>& peaks, int median_window_size) {
    int n = (int)spectral_flux.size();
    peaks.assign(n, 0.0);

    if (n == 0) return;

    const double flux_constant = 2.0;
    const double flux_rms = 0.0;

    if (median_window_size < 1) median_window_size = 1;
    const int half = median_window_size / 2;

    // Буфер для медианного окна — выделяется один раз, переиспользуется.
    std::vector<double> median_window;
    median_window.reserve(median_window_size);

    for (int i = 0; i < n; i++) {
        median_window.clear();

        if (i < half) {
            int actual_size = i + half;
            if (actual_size < 1) actual_size = 1;
            for (int j = 0; j < actual_size; j++) {
                median_window.push_back(spectral_flux[j]);
            }
        }
        else if (i > n - half) {
            int start = i - half;
            int actual_size = n - start;
            if (actual_size < 1) actual_size = 1;
            for (int j = 0; j < actual_size; j++) {
                median_window.push_back(spectral_flux[start + j]);
            }
        }
        else {
            int start = i - half;
            for (int j = 0; j < median_window_size; j++) {
                median_window.push_back(spectral_flux[start + j]);
            }
        }

        int actual_size = (int)median_window.size();
        if (actual_size < 1) continue;

        int median_idx = actual_size / 2;

        // std::nth_element — медиана за O(N) без полной сортировки.
        std::nth_element(median_window.begin(),
            median_window.begin() + median_idx,
            median_window.end());

        double median = median_window[median_idx];

        if (spectral_flux[i] > (median * flux_constant + flux_rms)) {
            peaks[i] = spectral_flux[i];
        }
    }
}

double FooBpmDetector::calc_bpm(const std::vector<double>& spectral_flux,
    const std::vector<double>& peaks,
    int num_fft_windows,
    double seconds_in_fft,
    double min_bpm,
    double max_bpm,
    bool do_peak_picking) {
    double max_sum = 0.0;
    double estimated_bpm = min_bpm;

    const std::vector<double>& src = do_peak_picking ? peaks : spectral_flux;
    int flux_size = (int)src.size();

    for (double tempo = min_bpm; tempo <= max_bpm; tempo += m_tempo_inc) {
        double tempo_offset_size = (double)num_fft_windows * (60.0 / tempo) / seconds_in_fft;
        int tempo_comparisons = (int)tempo_offset_size;
        if (tempo_comparisons < 1) continue;

        for (int tempo_offset = 0; tempo_offset < tempo_comparisons; tempo_offset++) {
            double sum = 0.0;
            int tempo_offset_multiple = 1;

            while ((int)(tempo_offset_size * tempo_offset_multiple + tempo_offset) < flux_size) {
                double offset_actual = tempo_offset_size * tempo_offset_multiple + tempo_offset;
                int offset_floor = (int)floor(offset_actual);
                int offset_ceiling = (int)ceil(offset_actual);

                if (offset_floor < 0) { tempo_offset_multiple++; continue; }
                if (offset_floor >= flux_size) break;

                double value;
                if (m_interpolate_flux && offset_ceiling > offset_floor && offset_ceiling < flux_size) {
                    double frac = offset_actual - offset_floor;
                    value = src[offset_floor] * (1.0 - frac) + src[offset_ceiling] * frac;
                }
                else value = src[offset_floor];

                sum += value;
                tempo_offset_multiple++;
            }

            if (tempo_offset_multiple > 1) sum = sum / (tempo_offset_multiple - 1);

            if (sum > max_sum) { max_sum = sum; estimated_bpm = tempo; }
            else if (tempo > estimated_bpm * 2 - 2 && tempo < estimated_bpm * 2 + 2 && sum > max_sum * 0.9) {
                max_sum = sum;
                estimated_bpm = tempo;
            }
        }
    }

    return estimated_bpm;
}