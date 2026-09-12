#pragma once

#ifdef max
#undef max
#endif

#ifdef min
#undef min
#endif

#include "kiss_fft.h"
#include <vector>
#include <cmath>
#include <algorithm>
#include <foobar2000/SDK/foobar2000.h>

enum WindowType {
    WINDOW_HANN = 0,
    WINDOW_HAMMING = 1,
    WINDOW_BLACKMAN = 2,
    WINDOW_RECTANGULAR = 3
};

class KissBpmDetector {
private:
    unsigned m_samplerate;
    int m_fft_size;
    int m_hop_size;
    int m_window_type;
    bool m_interpolate;
    kiss_fft_cfg m_cfg;

    std::vector<float> m_buffer;
    std::vector<float> m_window;
    std::vector<float> m_prev_mag;
    std::vector<float> m_raw_odf;

    void initWindow() {
        m_window.resize(m_fft_size);
        for (int i = 0; i < m_fft_size; ++i) {
            double x = 2.0 * 3.14159265358979323846 * i / (m_fft_size - 1);
            switch (m_window_type) {
            case WINDOW_HANN:
                m_window[i] = 0.5f * (1.0f - static_cast<float>(cos(x)));
                break;
            case WINDOW_HAMMING:
                m_window[i] = 0.54f - 0.46f * static_cast<float>(cos(x));
                break;
            case WINDOW_BLACKMAN:
                m_window[i] = 0.42f - 0.5f * static_cast<float>(cos(x)) + 0.08f * static_cast<float>(cos(2.0f * x));
                break;
            case WINDOW_RECTANGULAR:
            default:
                m_window[i] = 1.0f;
                break;
            }
        }
    }

    float parabolicInterpolation(float y1, float y2, float y3) {
        float a = (y1 + y3 - 2.0f * y2) / 2.0f;
        if (std::abs(a) < 1e-10f) return 0.0f;
        float b = (y3 - y1) / 2.0f;
        return -b / (2.0f * a);
    }

    std::vector<float> getProcessedODF(int local_window_size = 32) const {
        size_t n = m_raw_odf.size();
        if (n == 0) return {};

        std::vector<float> clean_odf(n, 0.0f);
        int half_win = local_window_size / 2;

        for (size_t i = 0; i < n; ++i) {
            float local_sum = 0.0f;
            int count = 0;

            for (int j = -half_win; j <= half_win; ++j) {
                int idx = static_cast<int>(i) + j;
                if (idx >= 0 && idx < static_cast<int>(n)) {
                    local_sum += m_raw_odf[idx];
                    count++;
                }
            }

            float local_mean = (count > 0) ? (local_sum / static_cast<float>(count)) : 0.0f;
            clean_odf[i] = (std::max)(0.0f, m_raw_odf[i] - local_mean);
        }

        return clean_odf;
    }

    float getBpmInternal() {
        if (m_raw_odf.size() < 100) return 0.0f;

        std::vector<float> odf = getProcessedODF(32);
        size_t n = odf.size();

        float odf_rate = static_cast<float>(m_samplerate) / static_cast<float>(m_hop_size);

        int min_lag = static_cast<int>(odf_rate * 60.0f / 195.0f);
        int max_lag = static_cast<int>(odf_rate * 60.0f / 75.0f);

        if (max_lag >= static_cast<int>(n / 2)) max_lag = static_cast<int>(n / 2) - 1;
        if (min_lag < 1) min_lag = 1;
        if (min_lag >= max_lag) return 0.0f;

        std::vector<float> autocorr(max_lag + 1, 0.0f);

        // 1. Вычисление сырой автокорреляции
        for (int lag = min_lag; lag <= max_lag; ++lag) {
            float corr = 0.0f;
            for (size_t i = 0; i < n - lag; ++i) {
                corr += odf[i] * odf[i + lag];
            }
            autocorr[lag] = corr / static_cast<float>(n - lag);
        }

        // 2. Harmonic Enhancement: суммируем энергии на двойном и половинном лаге,
        // чтобы подавить ложные пики на триолях (113 BPM / 120 BPM)
        float best_score = -1.0f;
        int best_lag = 0;

        for (int lag = min_lag; lag <= max_lag; ++lag) {
            float score = autocorr[lag];

            // Проверяем наличие повторения на кратном лаге (2x)
            int double_lag = lag * 2;
            if (double_lag <= max_lag) {
                score += 0.5f * autocorr[double_lag];
            }

            // Проверяем половинный лаг (0.5x)
            int half_lag = lag / 2;
            if (half_lag >= min_lag) {
                score += 0.25f * autocorr[half_lag];
            }

            if (score > best_score) {
                best_score = score;
                best_lag = lag;
            }
        }

        if (best_lag == 0) return 0.0f;

        float final_lag = static_cast<float>(best_lag);

        // 3. Параболическая интерполяция
        if (m_interpolate && best_lag > min_lag && best_lag < max_lag) {
            float y1 = autocorr[best_lag - 1];
            float y2 = autocorr[best_lag];
            float y3 = autocorr[best_lag + 1];

            if (y1 > 0.0f && y3 > 0.0f) {
                float offset = parabolicInterpolation(y1, y2, y3);
                if (offset > -0.5f && offset < 0.5f) {
                    final_lag += offset;
                }
            }
        }

        float seconds_per_beat = final_lag / odf_rate;
        if (seconds_per_beat <= 0.0f) return 0.0f;

        return 60.0f / seconds_per_beat;
    }

public:
    KissBpmDetector(unsigned samplerate, int fft_size = 2048, int hop_size = 256,
        int window_type = WINDOW_HAMMING, bool interpolate = true)
        : m_samplerate(samplerate),
        m_fft_size(fft_size),
        m_hop_size(hop_size),
        m_window_type(window_type),
        m_interpolate(interpolate) {

        m_cfg = kiss_fft_alloc(m_fft_size, 0, NULL, NULL);
        initWindow();
        m_prev_mag.resize(m_fft_size / 2 + 1, 0.0f);
    }

    ~KissBpmDetector() {
        if (m_cfg) {
            free(m_cfg);
        }
    }

    void reset() {
        m_buffer.clear();
        m_raw_odf.clear();
        std::fill(m_prev_mag.begin(), m_prev_mag.end(), 0.0f);
    }

    void setWindowType(int window_type) {
        m_window_type = window_type;
        initWindow();
    }

    void setInterpolate(bool interpolate) {
        m_interpolate = interpolate;
    }

    void inputMonoSamples(const float* samples, size_t count) {
        m_buffer.insert(m_buffer.end(), samples, samples + count);

        while (m_buffer.size() >= static_cast<size_t>(m_fft_size)) {
            processFrame(m_buffer.data());
            m_buffer.erase(m_buffer.begin(), m_buffer.begin() + m_hop_size);
        }
    }

    float getBpm() {
        return getBpmInternal();
    }

    float getBpm(bool auto_correct) {
        float bpm = getBpmInternal();

        if (!auto_correct || bpm <= 0.0f) {
            return bpm;
        }

        // Автокоррекция диапазона (если октава сместилась)
        if (bpm < 75.0f) {
            while (bpm < 75.0f && bpm > 0.0f) bpm *= 2.0f;
        }
        else if (bpm > 195.0f) {
            while (bpm > 195.0f) bpm /= 2.0f;
        }

        return bpm;
    }

private:
    void processFrame(const float* frame_data) {
        std::vector<kiss_fft_cpx> in(m_fft_size);
        std::vector<kiss_fft_cpx> out(m_fft_size);

        for (int i = 0; i < m_fft_size; ++i) {
            in[i].r = frame_data[i] * m_window[i];
            in[i].i = 0.0f;
        }

        kiss_fft(m_cfg, in.data(), out.data());

        float flux = 0.0f;

        // Берём широкий спектр до 3500 Гц для фиксации атак
        int max_bin = static_cast<int>(3500.0f * m_fft_size / m_samplerate);
        if (max_bin > m_fft_size / 2) max_bin = m_fft_size / 2;

        for (int i = 1; i <= max_bin; ++i) {
            float mag = std::sqrt(out[i].r * out[i].r + out[i].i * out[i].i);

            // Log-Scale Difference
            float prev_log = std::log10(1.0f + 100.0f * m_prev_mag[i]);
            float curr_log = std::log10(1.0f + 100.0f * mag);

            float diff = curr_log - prev_log;
            if (diff > 0.0f) {
                flux += diff;
            }
            m_prev_mag[i] = mag;
        }

        m_raw_odf.push_back(flux);
    }
};