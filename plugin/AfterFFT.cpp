// afterFFT Audio Bands 本体
#include "AfterFFT.h"

#include "afterfft/BandAnalyzer.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <exception>
#include <string>
#include <vector>

namespace {

// PiPL（AfterFFTPiPL.r）に書いた値と一致しているか、コンパイル時に確かめる
constexpr A_u_long kGlobalOutFlags =
    PF_OutFlag_DEEP_COLOR_AWARE | PF_OutFlag_I_USE_AUDIO | PF_OutFlag_SEND_UPDATE_PARAMS_UI;
constexpr A_u_long kGlobalOutFlags2 = PF_OutFlag2_SUPPORTS_THREADED_RENDERING;
static_assert(kGlobalOutFlags == 0x06100000, "PiPL の AE_Effect_Global_OutFlags と合わせる");
static_assert(kGlobalOutFlags2 == 0x08000000, "PiPL の AE_Effect_Global_OutFlags_2 と合わせる");
static_assert(PF_VERSION(AFFT_MAJOR_VERSION, AFFT_MINOR_VERSION, AFFT_BUG_VERSION, AFFT_STAGE_VERSION,
                         AFFT_BUILD_VERSION) == 98305,
              "PiPL の AE_Effect_Version と合わせる");

constexpr double kSampleRate = 48000.0;  // 解析に使うサンプルレート（AE が変換してくれる）
const char* const kFftSizeChoices = "1024|2048|4096|8192";
const char* const kBandCountChoices = "Off|8|16|32";
constexpr int kBandCountDefault = 3;  // 16
constexpr int kFftSizeDefault = 3;  // 4096（1 始まり）。2048 だと帯域の境目付近で隣の帯域に漏れが目立つ

AEGP_PluginID gPluginId = 0;

// 開発用の動作ログ（AFFT_DEBUG_LOG を定義したときだけ /tmp/afterfft.log に書く）
#ifdef AFFT_DEBUG_LOG
void debugLog(const char* fmt, ...) {
    FILE* f = std::fopen("/tmp/afterfft.log", "a");
    if (!f) return;
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    std::fprintf(f, "[%.3f] ", std::chrono::duration<double>(now).count());
    va_list ap;
    va_start(ap, fmt);
    std::vfprintf(f, fmt, ap);
    va_end(ap);
    std::fputc('\n', f);
    std::fclose(f);
}
#else
void debugLog(const char*, ...) {}
#endif

// ---------------------------------------------------------------- 文字列

void setErrorMessage(PF_OutData* out_data, const std::string& msg) {
    std::snprintf(out_data->return_msg, sizeof(out_data->return_msg), "%s", msg.c_str());
    out_data->out_flags |= PF_OutFlag_DISPLAY_ERROR_MESSAGE;
}

// ---------------------------------------------------------------- 時間

double toSeconds(const A_Time& t) {
    return t.scale ? static_cast<double>(t.value) / static_cast<double>(t.scale) : 0.0;
}

A_Time addFrames(const A_Time& start, const A_Time& frameDur, A_long frames) {
    // start と frameDur の分母をそろえて足す
    A_Time r;
    if (start.scale == frameDur.scale) {
        r.scale = start.scale;
        r.value = start.value + frameDur.value * frames;
    } else {
        const long long scale = static_cast<long long>(start.scale) * frameDur.scale;
        const long long value = static_cast<long long>(start.value) * frameDur.scale +
                                static_cast<long long>(frameDur.value) * start.scale * frames;
        // A_long に収まるよう、frameDur の分母で表し直す
        r.scale = frameDur.scale;
        r.value = static_cast<A_long>(std::llround(static_cast<double>(value) * frameDur.scale / scale));
    }
    return r;
}

// ---------------------------------------------------------------- 音声

// 整数／浮動小数の PCM をモノラルの float に変換する
std::vector<float> toMono(const void* data,
                          A_long numSamples,
                          A_long bytesPerSample,
                          A_long numChannels,
                          bool isSigned,
                          bool isFloat) {
    std::vector<float> mono(static_cast<std::size_t>(std::max<A_long>(numSamples, 0)), 0.0f);
    if (!data || numChannels <= 0) {
        return mono;
    }
    const auto* bytes = static_cast<const unsigned char*>(data);
    const std::size_t frameBytes = static_cast<std::size_t>(bytesPerSample) * numChannels;
    for (A_long i = 0; i < numSamples; ++i) {
        double sum = 0.0;
        for (A_long c = 0; c < numChannels; ++c) {
            const unsigned char* p = bytes + i * frameBytes + c * bytesPerSample;
            double v = 0.0;
            if (isFloat) {
                float f;
                std::memcpy(&f, p, sizeof(float));
                v = f;
            } else if (bytesPerSample == 1) {
                v = isSigned ? static_cast<signed char>(*p) / 128.0 : (static_cast<int>(*p) - 128) / 128.0;
            } else if (bytesPerSample == 2) {
                if (isSigned) {
                    int16_t s;
                    std::memcpy(&s, p, 2);
                    v = s / 32768.0;
                } else {
                    uint16_t s;
                    std::memcpy(&s, p, 2);
                    v = (static_cast<int>(s) - 32768) / 32768.0;
                }
            } else if (bytesPerSample == 4) {
                if (isSigned) {
                    int32_t s;
                    std::memcpy(&s, p, 4);
                    v = s / 2147483648.0;
                } else {
                    uint32_t s;
                    std::memcpy(&s, p, 4);
                    v = (static_cast<double>(s) - 2147483648.0) / 2147483648.0;
                }
            }
            sum += v;
        }
        mono[static_cast<std::size_t>(i)] = static_cast<float>(sum / numChannels);
    }
    return mono;
}

float peakOf(const std::vector<float>& s) {
    float peak = 0.0f;
    for (float v : s) peak = std::max(peak, std::fabs(v));
    return peak;
}

// 方法 A: エフェクトのレイヤーパラメーターから音声を取り出す。
// AE がレイヤーの位置・伸縮・タイムリマップ・オーディオレベルを反映した音を返してくれる。
// startSample / numSamples は「エフェクトのレイヤー時間」を 48kHz のサンプル数で表したもの。
PF_Err checkoutLayerAudio(PF_InData* in_data,
                          A_long startSample,
                          A_long numSamples,
                          std::vector<float>& out) {
    PF_LayerAudio audio = nullptr;
    PF_Err err = PF_CHECKOUT_LAYER_AUDIO(in_data,
                                         AFFT_AUDIO_LAYER,
                                         startSample,
                                         numSamples,
                                         static_cast<A_u_long>(kSampleRate),
                                         static_cast<PF_UFixed>(static_cast<A_u_long>(kSampleRate) << 16),
                                         2,  // 16bit
                                         2,  // ステレオ
                                         1,  // 符号あり
                                         &audio);
    if (!err && audio) {
        PF_SndSamplePtr data = nullptr;
        A_long gotSamples = 0, bps = 0, channels = 0, fmtSigned = 0;
        PF_UFixed rate = 0;
        err = PF_GET_AUDIO_DATA(in_data, audio, &data, &gotSamples, &rate, &bps, &channels, &fmtSigned);
        if (!err) {
            out = toMono(data, gotSamples, bps, channels, fmtSigned != 0, false);
            out.resize(static_cast<std::size_t>(numSamples), 0.0f);
        }
    }
    if (audio) {
        PF_CHECKIN_LAYER_AUDIO(in_data, audio);
    }
    if (!err && !audio) {
        err = PF_Err_BAD_CALLBACK_PARAM;
    }
    return err;
}

// 方法 B: 音声レイヤーのソースアイテムを AEGP で書き出す（方法 A で音が取れなかったとき用）。
// レイヤーの開始位置のずれは反映するが、タイムリマップとオーディオレベルは反映しない。
// compStart / numSamples はコンポジション時間で、48kHz のサンプル数。
PF_Err renderSourceAudio(AEGP_SuiteHandler& suites,
                         AEGP_LayerH audioLayerH,
                         const A_Time& compStart,
                         A_long numSamples,
                         std::vector<float>& out) {
    PF_Err err = PF_Err_NONE;
    AEGP_ItemH itemH = nullptr;
    ERR(suites.LayerSuite9()->AEGP_GetLayerSourceItem(audioLayerH, &itemH));
    A_Time sourceStart = {0, 1};
    ERR(suites.LayerSuite9()->AEGP_ConvertCompToLayerTime(audioLayerH, &compStart, &sourceStart));
    if (err || !itemH) {
        return err ? err : PF_Err_BAD_CALLBACK_PARAM;
    }

    out.assign(static_cast<std::size_t>(numSamples), 0.0f);

    // ソースの先頭より前は無音として扱う
    const double startSec = toSeconds(sourceStart);
    long long skip = 0;  // out の先頭から無音にするサンプル数
    double renderStartSec = startSec;
    if (startSec < 0.0) {
        skip = std::llround(-startSec * kSampleRate);
        renderStartSec = 0.0;
    }
    if (skip >= numSamples) {
        return PF_Err_NONE;
    }
    const A_long renderSamples = numSamples - static_cast<A_long>(skip);

    A_Time start;
    start.scale = static_cast<A_u_long>(kSampleRate);
    start.value = static_cast<A_long>(std::llround(renderStartSec * kSampleRate));
    A_Time duration;
    duration.scale = static_cast<A_u_long>(kSampleRate);
    duration.value = renderSamples;

    AEGP_SoundDataFormat fmt;
    AEFX_CLR_STRUCT(fmt);
    fmt.sample_rateF = kSampleRate;
    fmt.encoding = AEGP_SoundEncoding_FLOAT;
    fmt.bytes_per_sampleL = 4;
    fmt.num_channelsL = 2;

    AEGP_SoundDataH soundH = nullptr;
    ERR(suites.RenderSuite5()->AEGP_RenderNewItemSoundData(itemH, &start, &duration, &fmt, nullptr, nullptr, &soundH));
    if (!err && soundH) {
        AEGP_SoundDataFormat gotFmt;
        AEFX_CLR_STRUCT(gotFmt);
        A_long gotSamples = 0;
        void* samples = nullptr;
        ERR(suites.SoundDataSuite1()->AEGP_GetSoundDataFormat(soundH, &gotFmt));
        ERR(suites.SoundDataSuite1()->AEGP_GetNumSamples(soundH, &gotSamples));
        ERR(suites.SoundDataSuite1()->AEGP_LockSoundDataSamples(soundH, &samples));
        if (!err && samples) {
            const bool isFloat = gotFmt.encoding == AEGP_SoundEncoding_FLOAT;
            const A_long bps = isFloat ? 4 : gotFmt.bytes_per_sampleL;
            const std::vector<float> mono =
                toMono(samples, gotSamples, bps, gotFmt.num_channelsL,
                       gotFmt.encoding != AEGP_SoundEncoding_UNSIGNED_PCM, isFloat);
            const std::size_t n = std::min<std::size_t>(mono.size(), static_cast<std::size_t>(renderSamples));
            std::copy(mono.begin(), mono.begin() + static_cast<std::ptrdiff_t>(n),
                      out.begin() + static_cast<std::ptrdiff_t>(skip));
            suites.SoundDataSuite1()->AEGP_UnlockSoundDataSamples(soundH);
        }
        suites.SoundDataSuite1()->AEGP_DisposeSoundData(soundH);
    }
    return err;
}

// 「Audio Layer」で選ばれているレイヤーを取得する。未選択なら nullptr。
PF_Err getAudioLayer(AEGP_SuiteHandler& suites,
                     AEGP_EffectRefH effectH,
                     AEGP_CompH compH,
                     const A_Time& compTime,
                     AEGP_LayerH* layerPH) {
    PF_Err err = PF_Err_NONE;
    *layerPH = nullptr;
    AEGP_StreamRefH streamH = nullptr;
    ERR(suites.StreamSuite7()->AEGP_GetNewEffectStreamByIndex(gPluginId, effectH, AFFT_AUDIO_LAYER, &streamH));
    if (!err && streamH) {
        AEGP_StreamValue2 value;
        AEFX_CLR_STRUCT(value);
        ERR(suites.StreamSuite7()->AEGP_GetNewStreamValue(
            gPluginId, streamH, AEGP_LTimeMode_CompTime, &compTime, FALSE, &value));
        if (!err) {
            const AEGP_LayerIDVal id = value.val.layer_id;
            if (id != 0) {
                ERR(suites.LayerSuite9()->AEGP_GetLayerFromLayerID(compH, id, layerPH));
            }
            suites.StreamSuite7()->AEGP_DisposeStreamValue(&value);
        }
        suites.StreamSuite7()->AEGP_DisposeStream(streamH);
    }
    return err;
}

// ---------------------------------------------------------------- キーフレーム

// Band Count の値（0 / 8 / 16 / 32）
int bandCountOf(PF_ParamDef* params[]) {
    static const int kCounts[] = {0, 8, 16, 32};
    const int choice = std::clamp<int>(params[AFFT_BAND_COUNT]->u.pd.value, 1, 4);
    return kCounts[choice - 1];
}

A_long streamNumKeys(AEGP_SuiteHandler& suites, AEGP_EffectRefH effectH, PF_ParamIndex paramIndex) {
    AEGP_StreamRefH streamH = nullptr;
    A_long numKeys = 0;
    if (!suites.StreamSuite7()->AEGP_GetNewEffectStreamByIndex(gPluginId, effectH, paramIndex, &streamH) &&
        streamH) {
        suites.KeyframeSuite5()->AEGP_GetStreamNumKFs(streamH, &numKeys);
        suites.StreamSuite7()->AEGP_DisposeStream(streamH);
    }
    return numKeys;
}

PF_Err writeKeyframes(AEGP_SuiteHandler& suites,
                      AEGP_EffectRefH effectH,
                      PF_ParamIndex paramIndex,
                      const A_Time& compStart,
                      const A_Time& frameDur,
                      const std::vector<double>& values) {
    PF_Err err = PF_Err_NONE;
    AEGP_StreamRefH streamH = nullptr;
    ERR(suites.StreamSuite7()->AEGP_GetNewEffectStreamByIndex(gPluginId, effectH, paramIndex, &streamH));
    if (err || !streamH) {
        return err;
    }

    // 前回の解析結果のうち、今回のフレーム位置に乗らないキーフレームだけを消す。
    // AEGP_DeleteKeyframe は 1 回ごとにストリーム全体を取り消し履歴に積むため、
    // 全部消してから入れ直すと数万個で何分も固まる。同じ位置のキーは下の追加で値が上書きされる。
    const double fps = frameDur.value ? static_cast<double>(frameDur.scale) / frameDur.value : 30.0;
    const double startSec = toSeconds(compStart);
    A_long numKeys = 0;
    A_long deleted = 0;
    ERR(suites.KeyframeSuite5()->AEGP_GetStreamNumKFs(streamH, &numKeys));
    for (A_long k = numKeys - 1; !err && k >= 0; --k) {
        A_Time kt = {0, 1};
        ERR(suites.KeyframeSuite5()->AEGP_GetKeyframeTime(streamH, k, AEGP_LTimeMode_CompTime, &kt));
        const double pos = (toSeconds(kt) - startSec) * fps;
        const double frame = std::round(pos);
        const bool onFrame = std::fabs(pos - frame) < 1e-3 && frame >= 0 &&
                             frame < static_cast<double>(values.size());
        if (!err && !onFrame) {
            ERR(suites.KeyframeSuite5()->AEGP_DeleteKeyframe(streamH, k));
            ++deleted;
        }
    }
    debugLog("param %d: existing=%d deleted=%d", static_cast<int>(paramIndex), static_cast<int>(numKeys),
             static_cast<int>(deleted));

    AEGP_AddKeyframesInfoH akH = nullptr;
    ERR(suites.KeyframeSuite5()->AEGP_StartAddKeyframes(streamH, &akH));
    if (!err && akH) {
        for (std::size_t f = 0; !err && f < values.size(); ++f) {
            const A_Time t = addFrames(compStart, frameDur, static_cast<A_long>(f));
            A_long keyIndex = 0;
            ERR(suites.KeyframeSuite5()->AEGP_AddKeyframes(akH, AEGP_LTimeMode_CompTime, &t, &keyIndex));
            AEGP_StreamValue2 v;
            AEFX_CLR_STRUCT(v);
            v.streamH = streamH;
            v.val.one_d = values[f];
            ERR(suites.KeyframeSuite5()->AEGP_SetAddKeyframe(akH, keyIndex, &v));
        }
        // 失敗したときは追加を取り消す
        const PF_Err endErr = suites.KeyframeSuite5()->AEGP_EndAddKeyframes(err ? FALSE : TRUE, akH);
        if (!err) err = endErr;
    }
    suites.StreamSuite7()->AEGP_DisposeStream(streamH);
    return err;
}

// ---------------------------------------------------------------- 解析ボタン

PF_Err analyze(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* params[]) {
    PF_Err err = PF_Err_NONE;
    AEGP_SuiteHandler suites(in_data->pica_basicP);
    debugLog("analyze start");

    // エフェクトが載っているレイヤーとコンポジション
    AEGP_LayerH effectLayerH = nullptr;
    AEGP_CompH compH = nullptr;
    ERR(suites.PFInterfaceSuite1()->AEGP_GetEffectLayer(in_data->effect_ref, &effectLayerH));
    ERR(suites.LayerSuite9()->AEGP_GetLayerParentComp(effectLayerH, &compH));

    A_Time frameDur = {1, 30};
    A_Time compStart = {0, 1};
    A_Time layerDur = {0, 1};
    ERR(suites.CompSuite13()->AEGP_GetCompFrameDuration(compH, &frameDur));
    ERR(suites.LayerSuite9()->AEGP_GetLayerInPoint(effectLayerH, AEGP_LTimeMode_CompTime, &compStart));
    ERR(suites.LayerSuite9()->AEGP_GetLayerDuration(effectLayerH, AEGP_LTimeMode_CompTime, &layerDur));
    if (err) {
        setErrorMessage(out_data, "afterFFT: could not read the composition settings.");
        return err;
    }
    const double fps = frameDur.value ? static_cast<double>(frameDur.scale) / frameDur.value : 30.0;
    const A_long frameCount = static_cast<A_long>(std::floor(toSeconds(layerDur) * fps + 1e-6));
    if (frameCount <= 0) {
        setErrorMessage(out_data, "afterFFT: the layer has no frames to analyze.");
        return PF_Err_NONE;
    }

    // 解析の設定
    static const std::size_t kFftSizes[] = {1024, 2048, 4096, 8192};
    const int fftChoice = std::clamp<int>(params[AFFT_FFT_SIZE]->u.pd.value, 1, 4);
    afterfft::AnalyzerSettings settings;
    settings.fftSize = kFftSizes[fftChoice - 1];
    settings.floorDb = params[AFFT_FLOOR_DB]->u.fs_d.value;
    settings.floorFromPeak = params[AFFT_FLOOR_FROM_PEAK]->u.bd.value != 0;
    settings.attackMs = params[AFFT_ATTACK_MS]->u.fs_d.value;
    settings.releaseMs = params[AFFT_RELEASE_MS]->u.fs_d.value;
    settings.normalize = params[AFFT_NORMALIZE]->u.bd.value != 0;

    std::vector<afterfft::Band> bands = {
        {params[AFFT_BASS_LOW]->u.fs_d.value, params[AFFT_BASS_HIGH]->u.fs_d.value},
        {params[AFFT_MID_LOW]->u.fs_d.value, params[AFFT_MID_HIGH]->u.fs_d.value},
        {params[AFFT_HIGH_LOW]->u.fs_d.value, params[AFFT_HIGH_HIGH]->u.fs_d.value},
        {params[AFFT_CUSTOM_LOW]->u.fs_d.value, params[AFFT_CUSTOM_HIGH]->u.fs_d.value},
    };
    // スペクトラム: 後ろに Band 1〜N を足す（levels[AFFT_NUM_BANDS + i] が Band i+1）
    const int spectrumCount = bandCountOf(params);
    const std::vector<afterfft::Band> spectrum = afterfft::logSpacedBands(
        params[AFFT_SPECTRUM_LOW]->u.fs_d.value, params[AFFT_SPECTRUM_HIGH]->u.fs_d.value,
        static_cast<std::size_t>(spectrumCount));
    bands.insert(bands.end(), spectrum.begin(), spectrum.end());

    // 解析に必要な音声の範囲（前後に FFT の半分ずつ余白をとる）
    const A_long pad = static_cast<A_long>(settings.fftSize / 2);
    const A_long numSamples =
        static_cast<A_long>(std::ceil(frameCount * kSampleRate / fps)) + 2 * pad;

    // 方法 A: レイヤーパラメーターからの取り出し（エフェクトのレイヤー時間で指定）
    A_Time layerStart = {0, 1};
    ERR(suites.LayerSuite9()->AEGP_ConvertCompToLayerTime(effectLayerH, &compStart, &layerStart));
    const A_long startSample = static_cast<A_long>(std::llround(toSeconds(layerStart) * kSampleRate)) - pad;

    std::vector<float> samples;
    PF_Err audioErr = checkoutLayerAudio(in_data, startSample, numSamples, samples);
    debugLog("checkout: start=%d n=%d err=%d got=%zu peak=%.4f", static_cast<int>(startSample),
             static_cast<int>(numSamples), static_cast<int>(audioErr), samples.size(),
             static_cast<double>(peakOf(samples)));
    const char* method = "layer";

    // 方法 B: 取れなかった、または無音だったら、ソースアイテムから書き出す
    AEGP_EffectRefH effectH = nullptr;
    ERR(suites.PFInterfaceSuite1()->AEGP_GetNewEffectForEffect(gPluginId, in_data->effect_ref, &effectH));
    if (!err && (audioErr || peakOf(samples) == 0.0f)) {
        AEGP_LayerH audioLayerH = nullptr;
        ERR(getAudioLayer(suites, effectH, compH, compStart, &audioLayerH));
        if (!err && !audioLayerH) {
            setErrorMessage(out_data, "afterFFT: choose a layer in \"Audio Layer\".");
            suites.EffectSuite4()->AEGP_DisposeEffect(effectH);
            return PF_Err_NONE;
        }
        if (!err) {
            A_Time padStart = compStart;
            padStart.value -= static_cast<A_long>(std::llround(pad / kSampleRate * compStart.scale));
            std::vector<float> fallback;
            const PF_Err fbErr = renderSourceAudio(suites, audioLayerH, padStart, numSamples, fallback);
            if (!fbErr && (audioErr || peakOf(fallback) > 0.0f)) {
                samples.swap(fallback);
                audioErr = PF_Err_NONE;
                method = "source";
            }
        }
    }
    debugLog("analyze: frames=%d fps=%.3f samples=%zu peak=%.4f audioErr=%d method=%s err=%d",
             static_cast<int>(frameCount), fps, samples.size(), static_cast<double>(peakOf(samples)),
             static_cast<int>(audioErr), method, static_cast<int>(err));
    if (!err && audioErr) {
        setErrorMessage(out_data, "afterFFT: could not read audio from the selected layer.");
        if (effectH) suites.EffectSuite4()->AEGP_DisposeEffect(effectH);
        return PF_Err_NONE;
    }

    // 解析
    afterfft::AnalysisResult result;
    if (!err) {
        try {
            result = afterfft::analyzeBands(samples, kSampleRate, fps, static_cast<std::size_t>(frameCount),
                                            bands, settings, static_cast<double>(pad));
        } catch (const std::exception& e) {
            debugLog("analyze exception: %s", e.what());
            setErrorMessage(out_data, std::string("afterFFT: analysis failed: ") + e.what());
            if (effectH) suites.EffectSuite4()->AEGP_DisposeEffect(effectH);
            return PF_Err_NONE;
        }
    }

    // キーフレームの書き込み（1 回の取り消しで戻せるようにまとめる）
    debugLog("analysis computed");
    if (!err) {
        static const PF_ParamIndex kOutputs[AFFT_NUM_BANDS] = {
            AFFT_OUT_BASS, AFFT_OUT_MID, AFFT_OUT_HIGH, AFFT_OUT_CUSTOM};
        ERR(suites.UtilitySuite6()->AEGP_StartUndoGroup("afterFFT Analyze"));
        for (int b = 0; !err && b < AFFT_NUM_BANDS; ++b) {
            ERR(writeKeyframes(suites, effectH, kOutputs[b], compStart, frameDur, result.levels[b]));
        }
        // 使わない Band は、前の解析のキーが残っていれば 0 で上書きする
        // （キーを全部消すのは AEGP_DeleteKeyframe が遅くて現実的でない）
        const std::vector<double> zeros(static_cast<std::size_t>(frameCount), 0.0);
        for (int i = 0; !err && i < AFFT_MAX_SPECTRUM_BANDS; ++i) {
            const PF_ParamIndex index = AFFT_OUT_BAND_FIRST + i;
            if (i < spectrumCount) {
                ERR(writeKeyframes(suites, effectH, index, compStart, frameDur,
                                   result.levels[static_cast<std::size_t>(AFFT_NUM_BANDS + i)]));
            } else if (streamNumKeys(suites, effectH, index) > 0) {
                ERR(writeKeyframes(suites, effectH, index, compStart, frameDur, zeros));
            }
        }
        suites.UtilitySuite6()->AEGP_EndUndoGroup();
    }
    if (effectH) {
        suites.EffectSuite4()->AEGP_DisposeEffect(effectH);
    }

    debugLog("analyze done: err=%d", static_cast<int>(err));
    if (err) {
        setErrorMessage(out_data, "afterFFT: failed to write keyframes.");
    } else {
        out_data->out_flags |= PF_OutFlag_FORCE_RERENDER;
        (void)method;
    }
    return err;
}

// ---------------------------------------------------------------- コマンド

PF_Err About(PF_InData* in_data, PF_OutData* out_data, PF_ParamDef* /*params*/[], PF_LayerDef* /*output*/) {
    AEGP_SuiteHandler suites(in_data->pica_basicP);
    suites.ANSICallbacksSuite1()->sprintf(
        out_data->return_msg, "%s v%d.%d\r%s", AFFT_NAME, AFFT_MAJOR_VERSION, AFFT_MINOR_VERSION,
        "Writes per-band audio levels as keyframes for use in expressions.");
    return PF_Err_NONE;
}

PF_Err GlobalSetup(PF_InData* in_data, PF_OutData* out_data) {
    PF_Err err = PF_Err_NONE;
    out_data->my_version = PF_VERSION(AFFT_MAJOR_VERSION, AFFT_MINOR_VERSION, AFFT_BUG_VERSION,
                                      AFFT_STAGE_VERSION, AFFT_BUILD_VERSION);
    out_data->out_flags = kGlobalOutFlags;
    out_data->out_flags2 = kGlobalOutFlags2;

    if (in_data->appl_id != kAppID_Premiere) {
        AEGP_SuiteHandler suites(in_data->pica_basicP);
        ERR(suites.UtilitySuite6()->AEGP_RegisterWithAEGP(nullptr, AFFT_NAME, &gPluginId));
    }
    return err;
}

PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data) {
    PF_ParamDef def;

    AEFX_CLR_STRUCT(def);
    PF_ADD_LAYER("Audio Layer", PF_LayerDefault_MYSELF, DISK_AUDIO_LAYER);

    AEFX_CLR_STRUCT(def);
    PF_ADD_POPUP("FFT Size", 4, kFftSizeDefault, kFftSizeChoices, DISK_FFT_SIZE);

    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Floor (dB)", -120, -6, -96, -12, -30, PF_Precision_TENTHS, 0, 0, DISK_FLOOR_DB);

    // オン: Floor を「帯域の最大レベルから何 dB 下か」として扱う（曲の音量に左右されにくい）
    // オフ: Floor を dBFS の絶対値として扱う（0.1.0 までの動き）
    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOX("Floor From Peak", "Relative to band peak", TRUE, 0, DISK_FLOOR_FROM_PEAK);

    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Attack (ms)", 0, 2000, 0, 200, 10, PF_Precision_INTEGER, 0, 0, DISK_ATTACK_MS);

    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Release (ms)", 0, 5000, 0, 1000, 150, PF_Precision_INTEGER, 0, 0, DISK_RELEASE_MS);

    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Normalize", TRUE, 0, DISK_NORMALIZE);

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Frequency Bands (Hz)", DISK_BANDS_TOPIC_START);

    struct BandDef {
        const char* lowName;
        const char* highName;
        double low;
        double high;
        A_long lowId;
        A_long highId;
    };
    const BandDef bandDefs[AFFT_NUM_BANDS] = {
        {"Bass Low", "Bass High", 20, 250, DISK_BASS_LOW, DISK_BASS_HIGH},
        {"Mid Low", "Mid High", 250, 4000, DISK_MID_LOW, DISK_MID_HIGH},
        {"High Low", "High High", 4000, 20000, DISK_HIGH_LOW, DISK_HIGH_HIGH},
        {"Custom Low", "Custom High", 60, 120, DISK_CUSTOM_LOW, DISK_CUSTOM_HIGH},
    };
    for (const BandDef& b : bandDefs) {
        AEFX_CLR_STRUCT(def);
        PF_ADD_FLOAT_SLIDERX(b.lowName, 1, 24000, 20, 20000, b.low, PF_Precision_INTEGER, 0, 0, b.lowId);
        AEFX_CLR_STRUCT(def);
        PF_ADD_FLOAT_SLIDERX(b.highName, 1, 24000, 20, 20000, b.high, PF_Precision_INTEGER, 0, 0, b.highId);
    }

    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(DISK_BANDS_TOPIC_END);

    // スペクトラム: Spectrum Low〜High を対数で Band Count 本に等分する
    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Spectrum", DISK_SPECTRUM_TOPIC_START);
    // 本数を変えたら使わない出力を隠すので、変更を受け取る
    PF_ADD_POPUPX("Band Count", 4, kBandCountDefault, kBandCountChoices, PF_ParamFlag_SUPERVISE, DISK_BAND_COUNT);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Spectrum Low", 1, 24000, 20, 1000, 40, PF_Precision_INTEGER, 0, 0, DISK_SPECTRUM_LOW);
    AEFX_CLR_STRUCT(def);
    PF_ADD_FLOAT_SLIDERX("Spectrum High", 1, 24000, 1000, 20000, 16000, PF_Precision_INTEGER, 0, 0,
                         DISK_SPECTRUM_HIGH);
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(DISK_SPECTRUM_TOPIC_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_BUTTON("Keyframes", "Analyze", 0, PF_ParamFlag_SUPERVISE, DISK_ANALYZE);

    const char* const outNames[AFFT_NUM_BANDS] = {"Bass", "Mid", "High", "Custom"};
    const A_long outIds[AFFT_NUM_BANDS] = {DISK_OUT_BASS, DISK_OUT_MID, DISK_OUT_HIGH, DISK_OUT_CUSTOM};
    for (int b = 0; b < AFFT_NUM_BANDS; ++b) {
        AEFX_CLR_STRUCT(def);
        PF_ADD_FLOAT_SLIDERX(outNames[b], 0, 100, 0, 100, 0, PF_Precision_TENTHS, 0, 0, outIds[b]);
    }

    AEFX_CLR_STRUCT(def);
    PF_ADD_TOPIC("Spectrum Bands", DISK_OUT_BANDS_TOPIC_START);
    for (int i = 0; i < AFFT_MAX_SPECTRUM_BANDS; ++i) {
        char name[32];
        std::snprintf(name, sizeof(name), "Band %d", i + 1);
        AEFX_CLR_STRUCT(def);
        PF_ADD_FLOAT_SLIDERX(name, 0, 100, 0, 100, 0, PF_Precision_TENTHS, 0, 0, DISK_OUT_BAND_FIRST + i);
    }
    AEFX_CLR_STRUCT(def);
    PF_END_TOPIC(DISK_OUT_BANDS_TOPIC_END);

    AEFX_CLR_STRUCT(def);
    PF_ADD_CHECKBOXX("Show Meter", FALSE, 0, DISK_SHOW_METER);

    out_data->num_params = AFFT_NUM_PARAMS;
    return PF_Err_NONE;
}

// Band Count に合わせて、使わない Band 出力と、Off のときはスペクトラムの設定を隠す。
// AE ではパラメーターの表示・非表示はストリームの HIDDEN フラグで切り替える（SDK の Supervisor と同じ）。
PF_Err updateSpectrumVisibility(PF_InData* in_data, PF_ParamDef* params[]) {
    if (in_data->appl_id == kAppID_Premiere || gPluginId == 0) {
        return PF_Err_NONE;
    }
    PF_Err err = PF_Err_NONE;
    AEGP_SuiteHandler suites(in_data->pica_basicP);
    const int count = bandCountOf(params);

    AEGP_EffectRefH effectH = nullptr;
    ERR(suites.PFInterfaceSuite1()->AEGP_GetNewEffectForEffect(gPluginId, in_data->effect_ref, &effectH));
    if (err || !effectH) {
        return err;
    }
    auto setHidden = [&](PF_ParamIndex index, bool hide) {
        AEGP_StreamRefH streamH = nullptr;
        PF_Err e = suites.StreamSuite7()->AEGP_GetNewEffectStreamByIndex(gPluginId, effectH, index, &streamH);
        if (!e && streamH) {
            AEGP_DynStreamFlags flags = 0;
            e = suites.DynamicStreamSuite4()->AEGP_GetDynamicStreamFlags(streamH, &flags);
            const bool hidden = (flags & AEGP_DynStreamFlag_HIDDEN) != 0;
            if (!e && hidden != hide) {  // 変わるときだけ設定する
                e = suites.DynamicStreamSuite4()->AEGP_SetDynamicStreamFlag(streamH, AEGP_DynStreamFlag_HIDDEN,
                                                                           FALSE, hide ? TRUE : FALSE);
            }
            suites.StreamSuite7()->AEGP_DisposeStream(streamH);
        }
        return e;
    };
    ERR(setHidden(AFFT_SPECTRUM_LOW, count == 0));
    ERR(setHidden(AFFT_SPECTRUM_HIGH, count == 0));
    setHidden(AFFT_OUT_BANDS_TOPIC_START, count == 0);  // グループは隠せなくても困らないので結果は見ない
    for (int i = 0; !err && i < AFFT_MAX_SPECTRUM_BANDS; ++i) {
        ERR(setHidden(AFFT_OUT_BAND_FIRST + i, i >= count));
    }
    suites.EffectSuite4()->AEGP_DisposeEffect(effectH);
    debugLog("visibility: count=%d err=%d", count, static_cast<int>(err));
    return err;
}

PF_Err UserChangedParam(PF_InData* in_data,
                        PF_OutData* out_data,
                        PF_ParamDef* params[],
                        const PF_UserChangedParamExtra* which) {
    if (which && which->param_index == AFFT_ANALYZE) {
        return analyze(in_data, out_data, params);
    }
    if (which && which->param_index == AFFT_BAND_COUNT) {
        out_data->out_flags |= PF_OutFlag_REFRESH_UI;
        return updateSpectrumVisibility(in_data, params);
    }
    return PF_Err_NONE;
}

// 出力値のバーを重ねて描く（確認用）
// values を n 本のバーにして、下端 bottom から最大 maxH ピクセルの高さで横いっぱいに並べる
template <typename Pixel>
void drawBars(PF_LayerDef* output,
              const double* values,
              int n,
              const double (*colors)[3],
              A_long bottom,
              A_long maxH,
              decltype(Pixel::red) maxChan) {
    const A_long w = output->width;
    const A_long h = output->height;
    if (w <= 0 || h <= 0 || n <= 0) return;

    const A_long margin = std::max<A_long>(4, w / 40);
    const A_long gap = n > 8 ? std::max<A_long>(1, w / 400) : std::max<A_long>(2, w / 80);
    const A_long barW = std::max<A_long>(1, (w - 2 * margin - (n - 1) * gap) / n);

    for (int b = 0; b < n; ++b) {
        const A_long x0 = margin + b * (barW + gap);
        const A_long x1 = std::min<A_long>(w, x0 + barW);
        const A_long barH = static_cast<A_long>(std::lround(std::clamp(values[b], 0.0, 100.0) / 100.0 * maxH));
        const A_long y0 = std::max<A_long>(0, bottom - barH);
        for (A_long y = y0; y < bottom && y < h; ++y) {
            auto* row = reinterpret_cast<Pixel*>(reinterpret_cast<char*>(output->data) + y * output->rowbytes);
            for (A_long x = std::max<A_long>(0, x0); x < x1; ++x) {
                Pixel& p = row[x];
                p.alpha = maxChan;
                p.red = static_cast<decltype(Pixel::red)>(colors[b][0] * maxChan);
                p.green = static_cast<decltype(Pixel::red)>(colors[b][1] * maxChan);
                p.blue = static_cast<decltype(Pixel::red)>(colors[b][2] * maxChan);
            }
        }
    }
}

// 下段に Bass / Mid / High / Custom、その上の段にスペクトラムを描く
template <typename Pixel>
void drawMeter(PF_LayerDef* output, PF_ParamDef* params[], int spectrumCount, decltype(Pixel::red) maxChan) {
    const A_long w = output->width;
    const A_long h = output->height;
    const A_long margin = std::max<A_long>(4, w / 40);
    const A_long maxH = std::max<A_long>(1, h / 3);

    // バーの色: Bass 赤、Mid 黄、High 水色、Custom 白
    const double colors[AFFT_NUM_BANDS][3] = {{1.0, 0.3, 0.25}, {1.0, 0.85, 0.2}, {0.3, 0.8, 1.0}, {1.0, 1.0, 1.0}};
    const double values[AFFT_NUM_BANDS] = {
        params[AFFT_OUT_BASS]->u.fs_d.value,
        params[AFFT_OUT_MID]->u.fs_d.value,
        params[AFFT_OUT_HIGH]->u.fs_d.value,
        params[AFFT_OUT_CUSTOM]->u.fs_d.value,
    };
    drawBars<Pixel>(output, values, AFFT_NUM_BANDS, colors, h - margin, maxH, maxChan);

    if (spectrumCount > 0) {
        // スペクトラムは低音（赤）から高音（水色）へ色を変える
        double specValues[AFFT_MAX_SPECTRUM_BANDS];
        double specColors[AFFT_MAX_SPECTRUM_BANDS][3];
        for (int i = 0; i < spectrumCount; ++i) {
            const double t = spectrumCount > 1 ? static_cast<double>(i) / (spectrumCount - 1) : 0.0;
            specValues[i] = params[AFFT_OUT_BAND_FIRST + i]->u.fs_d.value;
            for (int c = 0; c < 3; ++c) specColors[i][c] = colors[0][c] * (1.0 - t) + colors[2][c] * t;
        }
        drawBars<Pixel>(output, specValues, spectrumCount, specColors, h - 2 * margin - maxH, maxH, maxChan);
    }
}

PF_Err Render(PF_InData* in_data, PF_OutData* /*out_data*/, PF_ParamDef* params[], PF_LayerDef* output) {
    PF_Err err = PF_Err_NONE;
    ERR(PF_COPY(&params[AFFT_INPUT]->u.ld, output, nullptr, nullptr));
    if (!err && params[AFFT_SHOW_METER]->u.bd.value) {
        const int spectrumCount = bandCountOf(params);
        if (PF_WORLD_IS_DEEP(output)) {
            drawMeter<PF_Pixel16>(output, params, spectrumCount, PF_MAX_CHAN16);
        } else {
            drawMeter<PF_Pixel8>(output, params, spectrumCount, PF_MAX_CHAN8);
        }
    }
    return err;
}

}  // namespace

extern "C" DllExport PF_Err PluginDataEntryFunction2(PF_PluginDataPtr inPtr,
                                                    PF_PluginDataCB2 inPluginDataCallBackPtr,
                                                    SPBasicSuite* /*inSPBasicSuitePtr*/,
                                                    const char* /*inHostName*/,
                                                    const char* /*inHostVersion*/) {
    debugLog("PluginDataEntryFunction2");
    // PF_REGISTER_EFFECT_EXT2 は中で result という変数を使う
    PF_Err result = PF_Err_INVALID_CALLBACK;
    result = PF_REGISTER_EFFECT_EXT2(inPtr, inPluginDataCallBackPtr, AFFT_NAME, AFFT_MATCH_NAME, AFFT_CATEGORY,
                                     AE_RESERVED_INFO, "EffectMain", "https://www.adobe.com");
    return result;
}

PF_Err EffectMain(PF_Cmd cmd,
                  PF_InData* in_data,
                  PF_OutData* out_data,
                  PF_ParamDef* params[],
                  PF_LayerDef* output,
                  void* extra) {
    PF_Err err = PF_Err_NONE;
    if (cmd != PF_Cmd_RENDER) debugLog("cmd %d", static_cast<int>(cmd));
    try {
        switch (cmd) {
            case PF_Cmd_ABOUT:
                err = About(in_data, out_data, params, output);
                break;
            case PF_Cmd_GLOBAL_SETUP:
                err = GlobalSetup(in_data, out_data);
                break;
            case PF_Cmd_PARAMS_SETUP:
                err = ParamsSetup(in_data, out_data);
                break;
            case PF_Cmd_USER_CHANGED_PARAM:
                err = UserChangedParam(in_data, out_data, params,
                                       reinterpret_cast<const PF_UserChangedParamExtra*>(extra));
                break;
            case PF_Cmd_UPDATE_PARAMS_UI:
                err = updateSpectrumVisibility(in_data, params);
                break;
            case PF_Cmd_RENDER:
                err = Render(in_data, out_data, params, output);
                break;
            default:
                break;
        }
    } catch (PF_Err& thrown) {
        err = thrown;
    } catch (...) {
        err = PF_Err_INTERNAL_STRUCT_DAMAGED;
    }
    return err;
}
