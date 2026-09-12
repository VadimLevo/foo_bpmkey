#pragma once

#include <foobar2000/SDK/foobar2000.h>
#include <foobar2000/helpers/helpers.h> 
#include <atlbase.h>
#include <atlapp.h>
#include <atltypes.h>
#include <atlwin.h>
#include <atlcrack.h>
#include <atlctrls.h>
#include "resource.h"
#include <vector>
#include <thread> 
#include <memory>
#include <cmath>
#include <algorithm>
#include <commdlg.h>
#include <string>
#include <atomic>
#include <mutex>
#include <map>
#include "FooBpmDetector.h"
#include "keyfinder.h"
#include "audiodata.h"
#include "config.h"
#include <float.h>

enum OverwriteResult {
    OW_YES = 1,
    OW_YES_ALL,
    OW_NO,
    OW_NO_ALL
};

class COverwritePromptDlg : public CDialogImpl<COverwritePromptDlg> {
public:
    enum { IDD = IDD_OVERWRITE_PROMPT };

    pfc::string8 m_msg;

    COverwritePromptDlg(const char* msg) : m_msg(msg) {}

    BEGIN_MSG_MAP(COverwritePromptDlg)
        MSG_WM_INITDIALOG(OnInitDialog)
        COMMAND_ID_HANDLER_EX(IDC_BTN_YES, OnBtnYes)
        COMMAND_ID_HANDLER_EX(IDC_BTN_YES_ALL, OnBtnYesAll)
        COMMAND_ID_HANDLER_EX(IDC_BTN_NO, OnBtnNo)
        COMMAND_ID_HANDLER_EX(IDC_BTN_NO_ALL, OnBtnNoAll)
    END_MSG_MAP()

    BOOL OnInitDialog(CWindow, LPARAM) {
        uSetDlgItemText(*this, IDC_STATIC_OVERWRITE_MSG, m_msg);
        return TRUE;
    }

    void OnBtnYes(UINT, int, CWindow) { EndDialog(OW_YES); }
    void OnBtnYesAll(UINT, int, CWindow) { EndDialog(OW_YES_ALL); }
    void OnBtnNo(UINT, int, CWindow) { EndDialog(OW_NO); }
    void OnBtnNoAll(UINT, int, CWindow) { EndDialog(OW_NO_ALL); }
};

class CEditValueDlg : public CDialogImpl<CEditValueDlg> {
public:
    enum { IDD = IDD_EDIT_VALUE };
    pfc::string8 m_value;

    CEditValueDlg(const char* initVal) : m_value(initVal) {}

    BEGIN_MSG_MAP(CEditValueDlg)
        MSG_WM_INITDIALOG(OnInitDialog)
        COMMAND_ID_HANDLER_EX(IDOK, OnOK)
        COMMAND_ID_HANDLER_EX(IDCANCEL, OnCancel)
    END_MSG_MAP()

    BOOL OnInitDialog(CWindow, LPARAM) {
        uSetDlgItemText(*this, IDC_EDIT_INPUT, m_value);

        CEdit edit;
        edit = GetDlgItem(IDC_EDIT_INPUT);
        if (edit.IsWindow()) {
            edit.SetSelAll();
            edit.SetFocus();
        }
        return FALSE;
    }

    void OnOK(UINT, int, CWindow) {
        m_value = uGetDlgItemText(*this, IDC_EDIT_INPUT);
        m_value.replace_char(',', '.');
        EndDialog(IDOK);
    }

    void OnCancel(UINT, int, CWindow) {
        EndDialog(IDCANCEL);
    }
};

struct BiquadLPF {
    float b0 = 0, b1 = 0, b2 = 0, a1 = 0, a2 = 0;

    void init(float cutoff, float samplerate) {
        if (cutoff <= 0 || cutoff >= samplerate / 2) {
            b0 = 1.0f; b1 = 0; b2 = 0; a1 = 0; a2 = 0;
            return;
        }
        float w0 = 2.0f * 3.14159265358979323846f * cutoff / samplerate;
        float alpha = sin(w0) / (2.0f * 0.7071f);
        float a0 = 1.0f + alpha;

        b0 = ((1.0f - cos(w0)) / 2.0f) / a0;
        b1 = (1.0f - cos(w0)) / a0;
        b2 = ((1.0f - cos(w0)) / 2.0f) / a0;
        a1 = (-2.0f * cos(w0)) / a0;
        a2 = (1.0f - alpha) / a0;
    }

    inline float process(float in, float& z1, float& z2) {
        float out = in * b0 + z1;
        z1 = in * b1 + z2 - a1 * out;
        z2 = in * b2 - a2 * out;
        return out;
    }
};

struct TrackResult {
    metadb_handle_ptr handle;
    pfc::string8 title;
    float bpm = 0.0f;
    pfc::string8 key;
};

static pfc::string8 KeyToString(KeyFinder::key_t key) {
    switch (key) {
    case KeyFinder::A_MAJOR: return "A";
    case KeyFinder::A_MINOR: return "Am";
    case KeyFinder::B_FLAT_MAJOR: return "Bb";
    case KeyFinder::B_FLAT_MINOR: return "Bbm";
    case KeyFinder::B_MAJOR: return "B";
    case KeyFinder::B_MINOR: return "Bm";
    case KeyFinder::C_MAJOR: return "C";
    case KeyFinder::C_MINOR: return "Cm";
    case KeyFinder::D_FLAT_MAJOR: return "Db";
    case KeyFinder::D_FLAT_MINOR: return "C#m";
    case KeyFinder::D_MAJOR: return "D";
    case KeyFinder::D_MINOR: return "Dm";
    case KeyFinder::E_FLAT_MAJOR: return "Eb";
    case KeyFinder::E_FLAT_MINOR: return "Ebm";
    case KeyFinder::E_MAJOR: return "E";
    case KeyFinder::E_MINOR: return "Em";
    case KeyFinder::F_MAJOR: return "F";
    case KeyFinder::F_MINOR: return "Fm";
    case KeyFinder::G_FLAT_MAJOR: return "Gb";
    case KeyFinder::G_FLAT_MINOR: return "F#m";
    case KeyFinder::G_MAJOR: return "G";
    case KeyFinder::G_MINOR: return "Gm";
    case KeyFinder::A_FLAT_MAJOR: return "Ab";
    case KeyFinder::A_FLAT_MINOR: return "G#m";
    default: return "";
    }
}

static pfc::string8 FormatBpmValue(float bpm) {
    if (bpm <= 0.0f) return "N/A";

    int round_mode = cfg_bpm_round;
    char buffer[32];

    if (round_mode == 0) {
        sprintf_s(buffer, sizeof(buffer), "%.0f", bpm);
    }
    else if (round_mode == 1) {
        sprintf_s(buffer, sizeof(buffer), "%.1f", bpm);
        char* p = strchr(buffer, '.');
        if (p && p[1] == '0' && p[2] == '\0') {
            p[0] = '\0';
        }
    }
    else {
        sprintf_s(buffer, sizeof(buffer), "%.2f", bpm);
        char* p = strchr(buffer, '.');
        if (p) {
            char* end = buffer + strlen(buffer) - 1;
            while (end > p && *end == '0') {
                *end = '\0';
                end--;
            }
            if (p[1] == '\0') {
                p[0] = '\0';
            }
        }
    }

    return buffer;
}

class my_tag_filter : public file_info_filter {
    std::vector<TrackResult> m_data;
public:
    my_tag_filter(const std::vector<TrackResult>& data) : m_data(data) {}

    bool apply_filter(metadb_handle_ptr p_location, t_filestats, file_info& p_info) override {
        for (const auto& r : m_data) {
            if (r.handle == p_location) {
                if (r.bpm > 0) {
                    p_info.meta_set(cfg_tag_bpm.get_ptr(), FormatBpmValue(r.bpm).get_ptr());
                }
                if (!r.key.is_empty() && r.key != "Error") {
                    p_info.meta_set(cfg_tag_key.get_ptr(), r.key.get_ptr());
                }
                return true;
            }
        }
        return false;
    }
};

class CBpmKeyDialog : public CDialogImpl<CBpmKeyDialog> {
private:
    std::shared_ptr<std::atomic<bool>> m_alive = std::make_shared<std::atomic<bool>>(true);
public:
    enum { IDD = IDD_MAIN };

    CListViewCtrl m_list;
    std::vector<TrackResult> m_results;
    metadb_handle_list m_tracks_to_process;

    std::atomic<bool> m_cancelAnalysis;
    std::thread m_analysisThread;

    // Снимок исходных прямоугольников кнопок из .rc (сделан один раз).
    struct BtnRect { int id; CRect rc; };
    std::vector<BtnRect> m_btnRects;
    bool m_btnRectsValid = false;
    int m_rcBottomY = 0;  // нижняя граница кнопок в исходном .rc (в клиентских координатах)

    CBpmKeyDialog(metadb_handle_list_cref tracks)
        : m_tracks_to_process(tracks),
        m_cancelAnalysis(false) {

        for (size_t i = 0; i < tracks.get_count(); ++i) {
            auto track = tracks[i];
            TrackResult res;
            res.handle = track;

            file_info_impl info;
            if (track->get_info(info)) {
                const char* title = info.meta_get("TITLE", 0);
                res.title = title ? title : track->get_path();
            }
            else {
                res.title = track->get_path();
            }
            m_results.push_back(res);
        }
    }

    ~CBpmKeyDialog() {
        CancelAnalysis();
    }

    BEGIN_MSG_MAP(CBpmKeyDialog)
        MSG_WM_INITDIALOG(OnInitDialog)
        MSG_WM_DESTROY(OnDestroy)
        MSG_WM_SIZE(OnSize)
        MSG_WM_GETMINMAXINFO(OnGetMinMaxInfo)
        MSG_WM_CLOSE(OnClose)
        NOTIFY_HANDLER_EX(IDC_LIST, NM_DBLCLK, OnListDblClick)
        COMMAND_ID_HANDLER_EX(IDC_BTN_MUL2, OnBtnMul2)
        COMMAND_ID_HANDLER_EX(IDC_BTN_DIV2, OnBtnDiv2)
        COMMAND_ID_HANDLER_EX(IDC_BTN_ROUND, OnBtnRound)
        COMMAND_ID_HANDLER_EX(IDC_BTN_METRONOME, OnBtnMetronome)
        COMMAND_ID_HANDLER_EX(IDC_BTN_SAVE, OnBtnSave)
        COMMAND_ID_HANDLER_EX(IDC_BTN_EXPORT, OnBtnExport)
        COMMAND_ID_HANDLER_EX(IDCANCEL, OnCloseCmd)
    END_MSG_MAP()

    BOOL OnInitDialog(CWindow /*wndFocus*/, LPARAM /*lInitParam*/) {
        m_list = GetDlgItem(IDC_LIST);
        m_list.SetExtendedListViewStyle(LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);

        m_list.InsertColumn(0, L"Title", LVCFMT_LEFT, 250);
        m_list.InsertColumn(1, L"BPM", LVCFMT_LEFT, 70);
        m_list.InsertColumn(2, L"Key", LVCFMT_LEFT, 60);

        for (size_t i = 0; i < m_results.size(); ++i) {
            int idx = m_list.InsertItem((int)i, pfc::stringcvt::string_os_from_utf8(m_results[i].title).get_ptr());
            m_list.SetItemText(idx, 1, L"...");
            m_list.SetItemText(idx, 2, L"...");
        }

        RestoreWindowGeometry();

        // Снимок расположения кнопок делаем ПОСЛЕ восстановления геометрии,
        // чтобы дельта по Y в первом OnSize была ~0.
        CaptureButtonLayout();

        StartAnalysis();
        return TRUE;
    }

    // ===== Геометрия окна =====

    void RestoreWindowGeometry() {
        const char* geom = cfg_dialog_geometry.get_ptr();
        if (!geom || !*geom) return;

        int x = 0, y = 0, w = 0, h = 0;
        if (sscanf_s(geom, "%d,%d,%d,%d", &x, &y, &w, &h) == 4) {
            if (w > 300 && h > 200) {
                RECT wa;
                SystemParametersInfo(SPI_GETWORKAREA, 0, &wa, 0);
                if (x < wa.left || y < wa.top || x + w > wa.right || y + h > wa.bottom) {
                    x = wa.left + 100;
                    y = wa.top + 100;
                }
                SetWindowPos(nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
            }
        }
    }

    void SaveWindowGeometry() {
        if (!IsWindow()) return;
        WINDOWPLACEMENT wp = {};
        wp.length = sizeof(wp);
        if (GetWindowPlacement(&wp)) {
            RECT r = wp.rcNormalPosition;
            pfc::string8 geom;
            geom << (int)r.left << "," << (int)r.top << ","
                << (int)(r.right - r.left) << "," << (int)(r.bottom - r.top);
            cfg_dialog_geometry = geom;
        }
    }

    void OnClose() {
        SaveWindowGeometry();
        DestroyWindow();
    }

    // ===== Снимок расположения кнопок =====

    void CaptureButtonLayout() {
        if (m_btnRectsValid) return;

        static const int ids[] = {
            IDC_BTN_MUL2, IDC_BTN_DIV2, IDC_BTN_ROUND,
            IDC_BTN_METRONOME, IDC_BTN_SAVE, IDC_BTN_EXPORT, IDCANCEL
        };

        m_btnRects.clear();
        int maxBottom = 0;

        for (int id : ids) {
            CWindow btn = GetDlgItem(id);
            if (!btn.IsWindow()) continue;
            CRect r;
            btn.GetWindowRect(&r);
            ScreenToClient(&r);
            m_btnRects.push_back({ id, r });
            if (r.bottom > maxBottom) maxBottom = r.bottom;
        }

        m_rcBottomY = maxBottom;
        m_btnRectsValid = !m_btnRects.empty();
    }

    // ===== WM_SIZE: список растягиваем, строку кнопок сдвигаем целиком =====

    void OnSize(UINT nType, CSize size) {
        if (nType == SIZE_MINIMIZED) return;
        if (!m_list.IsWindow()) return;
        if (size.cx <= 0 || size.cy <= 0) return;

        if (!m_btnRectsValid) {
            CaptureButtonLayout();
            if (!m_btnRectsValid) return;
        }

        const int margin = 8;

        // Исходная высота клиентской области (по .rc): нижняя граница кнопок + margin
        int origClientH = m_rcBottomY + margin;

        // Насколько окно стало выше/ниже исходного.
        int deltaY = size.cy - origClientH;

        // Верхняя граница кнопок (минимальный top среди них)
        int minBtnTop = INT_MAX;
        for (const auto& b : m_btnRects) {
            if (b.rc.top < minBtnTop) minBtnTop = b.rc.top;
        }

        // Список: сверху, растягиваем по ширине и вниз до кнопок.
        int listX = margin;
        int listY = margin;
        int listW = size.cx - margin * 2;
        int listH = (minBtnTop + deltaY) - listY - margin;
        if (listW < 100) listW = 100;
        if (listH < 50) listH = 50;

        m_list.SetWindowPos(nullptr, listX, listY, listW, listH, SWP_NOZORDER);

        // Кнопки: НЕ трогаем ни X, ни ширину, ни высоту.
        // Сдвигаем всю группу на одну и ту же дельту по Y.
        for (const auto& b : m_btnRects) {
            CWindow btn = GetDlgItem(b.id);
            if (!btn.IsWindow()) continue;
            int newX = b.rc.left;
            int newY = b.rc.top + deltaY;
            int w = b.rc.Width();
            int h = b.rc.Height();
            btn.SetWindowPos(nullptr, newX, newY, w, h, SWP_NOZORDER);
        }
    }

    void OnGetMinMaxInfo(LPMINMAXINFO lpMMI) {
        lpMMI->ptMinTrackSize.x = 480;
        lpMMI->ptMinTrackSize.y = 320;
    }

    // ===== List / analysis =====

    LRESULT OnListDblClick(LPNMHDR pnmh) {
        NMITEMACTIVATE* pia = reinterpret_cast<NMITEMACTIVATE*>(pnmh);

        if (pia->iItem >= 0 && pia->iItem < (int)m_results.size() && pia->iSubItem == 1) {
            pfc::string8 current_bpm = FormatBpmValue(m_results[pia->iItem].bpm);
            CEditValueDlg dlg(current_bpm.get_ptr());
            if (dlg.DoModal(m_hWnd) == IDOK) {
                float new_bpm = (float)atof(dlg.m_value.get_ptr());
                if (new_bpm >= 0.0f) {
                    m_results[pia->iItem].bpm = new_bpm;
                    UpdateRow(pia->iItem);
                }
            }
        }
        return 0;
    }

    void CancelAnalysis() {
        m_cancelAnalysis = true;
        if (m_analysisThread.joinable()) {
            m_analysisThread.join();
        }
    }

    void OnDestroy() {
        SaveWindowGeometry();
        if (m_alive) {
            m_alive->store(false, std::memory_order_release);
        }
        m_cancelAnalysis = true;
        CancelAnalysis();
        SetMsgHandled(FALSE);
    }

    void SaveTags() {
        if (m_results.empty()) return;

        metadb_handle_list approved_handles;
        std::vector<TrackResult> approved_results;

        bool bpm_yes_to_all = false;
        bool bpm_no_to_all = false;
        bool key_yes_to_all = false;
        bool key_no_to_all = false;

        for (size_t i = 0; i < m_tracks_to_process.get_count(); ++i) {
            auto track = m_tracks_to_process[i];
            const auto& res = m_results[i];

            bool has_bpm_to_write = (res.bpm > 0);
            bool has_key_to_write = (!res.key.is_empty() && res.key != "Error");

            if (!has_bpm_to_write && !has_key_to_write) {
                continue;
            }

            file_info_impl info;
            bool has_existing_bpm = false;
            bool has_existing_key = false;
            pfc::string8 cur_bpm_val = "";
            pfc::string8 cur_key_val = "";

            if (track->get_info(info)) {
                const char* b = info.meta_get(cfg_tag_bpm.get_ptr(), 0);
                const char* k = info.meta_get(cfg_tag_key.get_ptr(), 0);
                if (b && strlen(b) > 0) {
                    has_existing_bpm = true;
                    cur_bpm_val = b;
                }
                if (k && strlen(k) > 0) {
                    has_existing_key = true;
                    cur_key_val = k;
                }
            }

            bool write_bpm = false;
            if (has_bpm_to_write) {
                if (has_existing_bpm) {
                    if (!bpm_yes_to_all && !bpm_no_to_all) {
                        pfc::string8 msg;
                        msg << "Track: " << res.title << "\n\n";
                        msg << "BPM: " << cur_bpm_val << " → " << FormatBpmValue(res.bpm) << "\n";
                        msg << "\nOverwrite BPM tag?";

                        COverwritePromptDlg dlg(msg.get_ptr());
                        INT_PTR code = dlg.DoModal(m_hWnd);

                        if (code == OW_YES_ALL) {
                            bpm_yes_to_all = true;
                            write_bpm = true;
                        }
                        else if (code == OW_YES) {
                            write_bpm = true;
                        }
                        else if (code == OW_NO_ALL) {
                            bpm_no_to_all = true;
                            write_bpm = false;
                        }
                        else {
                            write_bpm = false;
                        }
                    }
                    else if (bpm_yes_to_all) {
                        write_bpm = true;
                    }
                    else if (bpm_no_to_all) {
                        write_bpm = false;
                    }
                }
                else {
                    write_bpm = true;
                }
            }

            bool write_key = false;
            if (has_key_to_write) {
                if (has_existing_key) {
                    if (!key_yes_to_all && !key_no_to_all) {
                        pfc::string8 msg;
                        msg << "Track: " << res.title << "\n\n";
                        msg << "Key: " << cur_key_val << " → " << res.key << "\n";
                        msg << "\nOverwrite Key tag?";

                        COverwritePromptDlg dlg(msg.get_ptr());
                        INT_PTR code = dlg.DoModal(m_hWnd);

                        if (code == OW_YES_ALL) {
                            key_yes_to_all = true;
                            write_key = true;
                        }
                        else if (code == OW_YES) {
                            write_key = true;
                        }
                        else if (code == OW_NO_ALL) {
                            key_no_to_all = true;
                            write_key = false;
                        }
                        else {
                            write_key = false;
                        }
                    }
                    else if (key_yes_to_all) {
                        write_key = true;
                    }
                    else if (key_no_to_all) {
                        write_key = false;
                    }
                }
                else {
                    write_key = true;
                }
            }

            if (write_bpm || write_key) {
                TrackResult write_res;
                write_res.handle = res.handle;
                write_res.title = res.title;

                if (write_bpm) {
                    write_res.bpm = res.bpm;
                }
                if (write_key) {
                    write_res.key = res.key;
                }

                approved_handles.add_item(track);
                approved_results.push_back(write_res);
            }
        }

        if (approved_handles.get_count() > 0) {
            metadb_io_v2::get()->update_info_async(
                approved_handles,
                new service_impl_t<my_tag_filter>(approved_results),
                core_api::get_main_window(),
                metadb_io_v2::op_flag_delay_ui,
                nullptr
            );
        }
    }

    void UpdateRow(int idx) {
        if (!IsWindow()) return;

        auto& res = m_results[idx];

        pfc::string8 bpm_str = FormatBpmValue(res.bpm);
        m_list.SetItemText(idx, 1, pfc::stringcvt::string_os_from_utf8(bpm_str).get_ptr());
        m_list.SetItemText(idx, 2, pfc::stringcvt::string_os_from_utf8(res.key).get_ptr());
    }

    // ===== АГРЕГАТОРЫ =====
    float getMode(const std::vector<float>& values) {
        if (values.empty()) return 0.0f;

        std::map<int, std::vector<float>> groups;
        for (float v : values) {
            int key = (int)std::round(v * 2.0f);
            groups[key].push_back(v);
        }

        int max_count = 0;
        float mode = values[0];
        for (const auto& group : groups) {
            if ((int)group.second.size() > max_count) {
                max_count = (int)group.second.size();
                float sum = 0.0f;
                for (float v : group.second) sum += v;
                mode = sum / (float)group.second.size();
            }
        }
        return mode;
    }

    float getMedian(std::vector<float> values) {
        if (values.empty()) return 0.0f;
        std::sort(values.begin(), values.end());
        size_t n = values.size();
        if (n % 2 == 0) {
            return (values[n / 2 - 1] + values[n / 2]) / 2.0f;
        }
        else {
            return values[n / 2];
        }
    }

    float getAverage(const std::vector<float>& values) {
        if (values.empty()) return 0.0f;
        float sum = 0.0f;
        for (float v : values) sum += v;
        return sum / (float)values.size();
    }

    // ===== АНАЛИЗ ОДНОГО ОКНА =====
    float analyzeWindow(const std::vector<double>& mono_samples,
        size_t start_idx, size_t end_idx,
        unsigned sample_rate,
        double min_bpm, double max_bpm) {

        if (end_idx <= start_idx || end_idx > mono_samples.size()) {
            return 0.0f;
        }

        FooBpmDetector detector(sample_rate);
        detector.addSamplesDouble(mono_samples.data() + start_idx, end_idx - start_idx);

        float bpm = detector.getBpm(min_bpm, max_bpm);

        while (bpm < (float)min_bpm && bpm > 0.0f) bpm *= 2.0f;
        while (bpm > (float)max_bpm) bpm /= 2.0f;

        return bpm;
    }

    void StartAnalysis() {
        m_cancelAnalysis = false;

        auto alive = m_alive;

        m_analysisThread = std::thread([this, alive]() {
            for (size_t i = 0; i < m_tracks_to_process.get_count() && !m_cancelAnalysis; ++i) {
                if (m_cancelAnalysis) {
                    return;
                }

                auto track = m_tracks_to_process[i];
                TrackResult& res = m_results[i];

                input_helper input;
                abort_callback_dummy abort;

                try {
                    input.open(nullptr, track, 0, abort);

                    double track_len = track->get_length();
                    double start_time = 0.0;
                    double end_time = track_len;

                    if (track_len > 0.0) {
                        if (cfg_bpm_range_enabled) {
                            int start_p = (std::max)(0, (std::min)(100, (int)cfg_bpm_start_pct));
                            int end_p = (std::max)(0, (std::min)(100, (int)cfg_bpm_end_pct));
                            if (start_p < end_p) {
                                start_time = track_len * ((double)start_p / 100.0);
                                end_time = track_len * ((double)end_p / 100.0);
                            }
                        }

                        if (cfg_bpm_max_time_enabled && cfg_bpm_max_time_val > 0) {
                            if ((end_time - start_time) > cfg_bpm_max_time_val) {
                                end_time = start_time + cfg_bpm_max_time_val;
                            }
                        }
                    }

                    if (start_time > 0.0) {
                        try {
                            input.seek(start_time, abort);
                        }
                        catch (...) {}
                    }

                    int window_type = cfg_bpm_window_type;
                    bool interpolate = cfg_bpm_interpolate;
                    bool use_lpf = cfg_bpm_lpf_enabled;
                    float lpf_cutoff = (float)cfg_bpm_lpf_cutoff;
                    bool auto_correct = cfg_bpm_auto_correct;

                    int sample_time = cfg_bpm_sample_time;
                    int sample_count = cfg_bpm_sample_count;
                    int candidate_mode = cfg_bpm_candidate_mode;

                    window_type = std::clamp(window_type, 0, 3);
                    candidate_mode = std::clamp(candidate_mode, 0, 2);
                    if (sample_time < 1) sample_time = 10;
                    if (sample_count < 1) sample_count = 6;

                    console::print("================================");
                    pfc::string8 track_log_name = "Track: ";
                    track_log_name += res.title;
                    console::print(track_log_name);
                    console::print("=== BPM Detection Settings (FooBpm) ===");

                    pfc::string8 msg;
                    msg = "Window size: "; msg += pfc::format_int(sample_time); msg += " sec";
                    console::print(msg);

                    msg = "Window count: "; msg += pfc::format_int(sample_count);
                    console::print(msg);

                    msg = "BPM Range: "; msg += pfc::format_int(cfg_bpm_min); msg += " - "; msg += pfc::format_int(cfg_bpm_max);
                    console::print(msg);

                    const char* mode_names[] = { "Mode", "Median", "Average" };
                    msg = "Candidate Mode: "; msg += mode_names[candidate_mode];
                    console::print(msg);

                    console::print("================================");

                    // === 1. ЧИТАЕМ ВЕСЬ ТРЕК В mono_samples ===
                    std::vector<double> mono_samples;
                    unsigned final_srate = 44100;
                    double current_time = start_time;

                    BiquadLPF lpf;
                    float z1 = 0.0f, z2 = 0.0f;
                    bool lpf_initialized = false;

                    audio_chunk_impl chunk;

                    while (input.run(chunk, abort) && !m_cancelAnalysis) {
                        unsigned srate = chunk.get_sample_rate();
                        unsigned chans = chunk.get_channels();
                        size_t chunk_samples = chunk.get_sample_count();
                        const audio_sample* data = chunk.get_data();

                        if (chunk_samples == 0 || srate == 0) continue;

                        if (!lpf_initialized) {
                            final_srate = srate;
                            if (use_lpf) {
                                lpf.init(lpf_cutoff, static_cast<float>(srate));
                            }
                            lpf_initialized = true;
                        }

                        double remaining = end_time - current_time;
                        size_t samples_to_use = (size_t)(remaining * srate);
                        if (samples_to_use > chunk_samples) samples_to_use = chunk_samples;

                        for (size_t s = 0; s < samples_to_use; ++s) {
                            double mono_val = 0.0;
                            for (unsigned c = 0; c < chans; ++c) {
                                mono_val += data[s * chans + c];
                            }
                            double avg = mono_val / chans;

                            if (use_lpf) {
                                avg = lpf.process(static_cast<float>(avg), z1, z2);
                            }
                            mono_samples.push_back(avg);
                        }

                        current_time += (double)samples_to_use / (double)srate;
                        if (current_time >= end_time) break;
                    }

                    console::print("Track read into memory");

                    // === 2. АНАЛИЗИРУЕМ ОКНА ===
                    int min_bpm = cfg_bpm_min > 0 ? cfg_bpm_min : 75;
                    int max_bpm = cfg_bpm_max > min_bpm ? cfg_bpm_max : 195;

                    std::vector<float> window_bpms;

                    size_t total_samples = mono_samples.size();
                    if (total_samples > 0) {
                        size_t window_samples = (size_t)sample_time * final_srate;
                        if (window_samples > total_samples) {
                            window_samples = total_samples;
                        }

                        size_t window_count = (size_t)sample_count;
                        if (window_count > 1 && total_samples > window_samples) {
                            size_t max_start = total_samples - window_samples;
                            if (window_count == 1) {
                                size_t start_idx = 0;
                                size_t end_idx = start_idx + window_samples;
                                float bpm = analyzeWindow(mono_samples, start_idx, end_idx, final_srate, min_bpm, max_bpm);
                                if (bpm > 0) window_bpms.push_back(bpm);
                            }
                            else {
                                for (size_t w = 0; w < window_count && !m_cancelAnalysis; ++w) {
                                    double ratio = (double)w / (double)(window_count - 1);
                                    size_t start_idx = (size_t)(ratio * max_start);
                                    size_t end_idx = start_idx + window_samples;

                                    float bpm = analyzeWindow(mono_samples, start_idx, end_idx, final_srate, min_bpm, max_bpm);

                                    if (bpm > 0) {
                                        window_bpms.push_back(bpm);
                                    }

                                    msg = "Window ";
                                    msg += pfc::format_int((int)w + 1);
                                    msg += "/";
                                    msg += pfc::format_int((int)window_count);
                                    msg += " at ";
                                    msg += pfc::format_float((double)start_idx / (double)final_srate / 60.0, 0, 1);
                                    msg += " min: ";
                                    if (bpm > 0) {
                                        msg += pfc::format_float(bpm, 0, 2);
                                    }
                                    else {
                                        msg += "N/A";
                                    }
                                    console::print(msg);
                                }
                            }
                        }
                        else {
                            float bpm = analyzeWindow(mono_samples, 0, total_samples, final_srate, min_bpm, max_bpm);
                            if (bpm > 0) window_bpms.push_back(bpm);
                        }
                    }

                    // === 3. АГРЕГИРУЕМ ===
                    float final_bpm = 0.0f;
                    if (!window_bpms.empty()) {
                        switch (candidate_mode) {
                        case 0: final_bpm = getMode(window_bpms); break;
                        case 1: final_bpm = getMedian(window_bpms); break;
                        case 2: final_bpm = getAverage(window_bpms); break;
                        default: final_bpm = window_bpms[0]; break;
                        }

                        // ==== ОКТАВНАЯ И SWING-КОРРЕКЦИЯ ====
                        if (auto_correct) {
                            auto count_cluster = [&](float center, float tolerance) -> int {
                                int c = 0;
                                for (float wb : window_bpms) {
                                    if (fabs(wb - center) < tolerance) c++;
                                }
                                return c;
                                };

                            int min_cluster = (std::max)(3, (int)window_bpms.size() / 4);

                            if (final_bpm > 140.0f) {
                                float target = final_bpm / 2.0f;
                                int cnt = count_cluster(target, 3.0f);
                                if (cnt >= min_cluster) {
                                    msg = "[Fix half] ";
                                    msg += pfc::format_float(final_bpm, 0, 2);
                                    msg += " -> ";
                                    msg += pfc::format_float(target, 0, 2);
                                    msg += " (";
                                    msg += pfc::format_int(cnt);
                                    msg += "/";
                                    msg += pfc::format_int((int)window_bpms.size());
                                    msg += ")";
                                    console::print(msg);
                                    final_bpm = target;
                                }
                            }
                            else if (final_bpm > 0.0f && final_bpm < 90.0f) {
                                float target_double = final_bpm * 2.0f;
                                int cnt_double = count_cluster(target_double, 3.0f);

                                float target_swing = final_bpm * 1.6f;
                                int cnt_swing = count_cluster(target_swing, 3.0f);

                                if (cnt_double >= min_cluster && cnt_double >= cnt_swing) {
                                    msg = "[Fix double] ";
                                    msg += pfc::format_float(final_bpm, 0, 2);
                                    msg += " -> ";
                                    msg += pfc::format_float(target_double, 0, 2);
                                    msg += " (";
                                    msg += pfc::format_int(cnt_double);
                                    msg += "/";
                                    msg += pfc::format_int((int)window_bpms.size());
                                    msg += ")";
                                    console::print(msg);
                                    final_bpm = target_double;
                                }
                                else if (cnt_swing >= min_cluster && cnt_swing > cnt_double) {
                                    msg = "[Fix swing x1.6] ";
                                    msg += pfc::format_float(final_bpm, 0, 2);
                                    msg += " -> ";
                                    msg += pfc::format_float(target_swing, 0, 2);
                                    msg += " (";
                                    msg += pfc::format_int(cnt_swing);
                                    msg += "/";
                                    msg += pfc::format_int((int)window_bpms.size());
                                    msg += ")";
                                    console::print(msg);
                                    final_bpm = target_swing;
                                }
                            }
                        }
                        // ==== КОНЕЦ ОКТАВНОЙ КОРРЕКЦИИ ====

                        const char* mode_names2[] = { "Mode", "Median", "Average" };
                        msg = "Final BPM (";
                        msg += mode_names2[candidate_mode];
                        msg += "): ";
                        msg += pfc::format_float(final_bpm, 0, 2);
                        console::print(msg);

                        msg = "Window BPMs: ";
                        for (size_t s = 0; s < window_bpms.size(); ++s) {
                            if (s > 0) msg += ", ";
                            msg += pfc::format_float(window_bpms[s], 0, 2);
                        }
                        console::print(msg);
                    }

                    float result_bpm = final_bpm;
                    fb2k::inMainThread([this, i, result_bpm, alive]() {
                        if (!alive->load(std::memory_order_acquire)) return;
                        if (!m_cancelAnalysis && IsWindow()) {
                            m_results[i].bpm = result_bpm;
                            UpdateRow((int)i);
                        }
                        });

                    // === АНАЛИЗ ТОНАЛЬНОСТИ ===
                    pfc::string8 result_key;

                    if (!mono_samples.empty()) {
                        std::vector<double> processed_samples = mono_samples;
                        unsigned sample_rate_for_key = final_srate;

                        bool key_fast_mode = cfg_key_fast;

                        if (key_fast_mode && processed_samples.size() > 2) {
                            const int downsample_factor = 2;
                            const double new_sample_rate = (double)final_srate / downsample_factor;

                            // Anti-aliasing LPF: каскад из двух Biquad.
                            // Cutoff берём ниже Найквиста новой частоты (0.45 * new_rate),
                            // чтобы подавить частоты, которые иначе «свернутся» при децимации.
                            double lpf_cutoff_key = new_sample_rate * 0.45;

                            BiquadLPF lpf_stage1, lpf_stage2;
                            lpf_stage1.init((float)lpf_cutoff_key, (float)final_srate);
                            lpf_stage2.init((float)lpf_cutoff_key, (float)final_srate);

                            float kz1_a = 0.0f, kz2_a = 0.0f;
                            float kz1_b = 0.0f, kz2_b = 0.0f;

                            std::vector<double> downsampled;
                            downsampled.reserve(processed_samples.size() / downsample_factor);

                            // Децимация в один проход: фильтруем каждый семпл,
                            // берём каждый downsample_factor-й.
                            for (size_t s = 0; s < processed_samples.size(); ++s) {
                                float x = (float)processed_samples[s];
                                x = lpf_stage1.process(x, kz1_a, kz2_a);
                                x = lpf_stage2.process(x, kz1_b, kz2_b);

                                if ((s % downsample_factor) == 0) {
                                    downsampled.push_back((double)x);
                                }
                            }

                            processed_samples.swap(downsampled);
                            sample_rate_for_key = final_srate / downsample_factor;
                        }

                        KeyFinder::AudioData kfAudio;
                        KeyFinder::KeyFinder kf;

                        kfAudio.setFrameRate(sample_rate_for_key);
                        kfAudio.setChannels(1);
                        kfAudio.addToSampleCount(processed_samples.size());
                        for (size_t s = 0; s < processed_samples.size(); ++s) {
                            kfAudio.setSample(s, processed_samples[s]);
                        }

                        try {
                            KeyFinder::key_t keyResult = kf.keyOfAudio(kfAudio);
                            result_key = KeyToString(keyResult);
                        }
                        catch (...) {
                            result_key = "Error";
                        }
                    }

                    fb2k::inMainThread([this, i, result_key, alive]() {
                        if (!alive->load(std::memory_order_acquire)) return;
                        if (!m_cancelAnalysis && IsWindow()) {
                            m_results[i].key = result_key;
                            UpdateRow((int)i);
                        }
                        });

                }
                catch (...) {
                    fb2k::inMainThread([this, i, alive]() {
                        if (!alive->load(std::memory_order_acquire)) return;
                        if (!m_cancelAnalysis && IsWindow()) {
                            m_results[i].key = "Error";
                            UpdateRow((int)i);
                        }
                        });
                }

                if (m_cancelAnalysis) {
                    return;
                }
            }

            if (cfg_auto_save && !m_cancelAnalysis) {
                fb2k::inMainThread([this, alive]() {
                    if (!alive->load(std::memory_order_acquire)) return;
                    if (IsWindow()) {
                        SaveTags();
                    }
                    });
            }
            });
    }

    void OnBtnMul2(UINT, int, CWindow) {
        int idx = -1;
        while ((idx = m_list.GetNextItem(idx, LVNI_SELECTED)) != -1) {
            if (idx >= 0 && idx < (int)m_results.size()) {
                m_results[idx].bpm *= 2.0f;
                UpdateRow(idx);
            }
        }
    }

    void OnBtnDiv2(UINT, int, CWindow) {
        int idx = -1;
        while ((idx = m_list.GetNextItem(idx, LVNI_SELECTED)) != -1) {
            if (idx >= 0 && idx < (int)m_results.size()) {
                m_results[idx].bpm /= 2.0f;
                UpdateRow(idx);
            }
        }
    }

    void OnBtnRound(UINT, int, CWindow) {
        int idx = -1;
        bool has_selected = false;
        while ((idx = m_list.GetNextItem(idx, LVNI_SELECTED)) != -1) {
            has_selected = true;
            break;
        }

        if (!has_selected) {
            int result = uMessageBox(m_hWnd, "No tracks selected. Round all tracks to integer?",
                "Round All", MB_YESNO | MB_ICONQUESTION);
            if (result != IDYES) return;

            for (size_t i = 0; i < m_results.size(); ++i) {
                if (m_results[i].bpm > 0) {
                    m_results[i].bpm = std::round(m_results[i].bpm);
                }
            }
        }
        else {
            idx = -1;
            while ((idx = m_list.GetNextItem(idx, LVNI_SELECTED)) != -1) {
                if (idx >= 0 && idx < (int)m_results.size() && m_results[idx].bpm > 0) {
                    m_results[idx].bpm = std::round(m_results[idx].bpm);
                }
            }
        }

        for (int i = 0; i < m_list.GetItemCount(); ++i) {
            UpdateRow(i);
        }

        m_list.RedrawItems(0, m_list.GetItemCount() - 1);
        m_list.UpdateWindow();
    }

    void OnBtnMetronome(UINT, int, CWindow) {
        metadb_handle_list items;
        int idx = -1;
        while ((idx = m_list.GetNextItem(idx, LVNI_SELECTED)) != -1) {
            if (idx >= 0 && idx < (int)m_results.size()) {
                items.add_item(m_results[idx].handle);
            }
        }

        if (items.get_count() == 0) {
            static_api_ptr_t<playlist_manager> pm;
            pm->activeplaylist_get_selected_items(items);
        }

        if (items.get_count() == 0) {
            metadb_handle_ptr now_playing;
            static_api_ptr_t<playback_control> pc;
            if (pc->get_now_playing(now_playing)) {
                items.add_item(now_playing);
            }
        }

        bool executed = false;

        for (service_enum_t<contextmenu_item> e; !e.finished(); ++e) {
            service_ptr_t<contextmenu_item> item = *e;
            size_t num_cmds = item->get_num_items();

            for (size_t j = 0; j < num_cmds; ++j) {
                pfc::string8 name;
                item->get_item_name(j, name);

                if (name.find_first("Metronome") != pfc_infinite || name.find_first("metronome") != pfc_infinite) {
                    item->item_execute_simple(j, pfc::guid_null, items, contextmenu_item::caller_playlist);
                    executed = true;
                    break;
                }
            }
            if (executed) break;
        }

        if (!executed) {
            uMessageBox(
                m_hWnd,
                "Metronome component foo_metrono was not found.\nPlease make sure the component is installed in foobar2000.",
                "Metronome Not Found",
                MB_OK | MB_ICONINFORMATION
            );
        }
    }

    void OnBtnSave(UINT, int, CWindow) {
        SaveTags();
    }

    void OnBtnExport(UINT, int, CWindow) {
        if (m_results.empty()) return;

        wchar_t szFile[MAX_PATH] = L"bpm_key_export.csv";
        OPENFILENAMEW ofn = { sizeof(OPENFILENAMEW) };
        ofn.hwndOwner = m_hWnd;
        ofn.lpstrFilter = L"CSV Files (*.csv)\0*.csv\0All Files (*.*)\0*.*\0";
        ofn.lpstrFile = szFile;
        ofn.nMaxFile = MAX_PATH;
        ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
        ofn.lpstrDefExt = L"csv";

        if (GetSaveFileNameW(&ofn)) {
            FILE* f = nullptr;
            if (_wfopen_s(&f, szFile, L"w, ccs=UTF-8") == 0 && f) {
                fwprintf(f, L"\xFEFF");
                fwprintf(f, L"Title,BPM,Key\n");
                for (const auto& res : m_results) {
                    pfc::stringcvt::string_wide_from_utf8 wTitle(res.title);
                    pfc::stringcvt::string_wide_from_utf8 wBpm(FormatBpmValue(res.bpm));
                    pfc::stringcvt::string_wide_from_utf8 wKey(res.key);

                    std::wstring titleStr = wTitle.get_ptr();
                    size_t pos = 0;
                    while ((pos = titleStr.find(L"\"", pos)) != std::wstring::npos) {
                        titleStr.replace(pos, 1, L"\"\"");
                        pos += 2;
                    }

                    fwprintf(f, L"\"%s\",%s,%s\n", titleStr.c_str(), wBpm.get_ptr(), wKey.get_ptr());
                }
                fclose(f);
            }
        }
    }

    void OnCloseCmd(UINT, int, CWindow) {
        SaveWindowGeometry();
        DestroyWindow();
    }

    void OnFinalMessage(HWND) override {
        if (m_analysisThread.joinable()) {
            m_cancelAnalysis = true;
            m_analysisThread.join();
        }
        delete this;
    }
};