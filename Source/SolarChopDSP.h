#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <numeric>
#include <string>
#include <vector>

namespace solarchop
{

static constexpr double kPi = 3.14159265358979323846;
static constexpr double kTwoPi = 6.28318530717958647692;

enum class BeatGridMode : int
{
    AutoBeats = 0,
    Transients = 1,
    QuarterNotes = 2,
    EighthNotes = 3,
    SixteenthNotes = 4
};

enum class SyncMode : int
{
    PitchLockWSOLA = 0,
    TapeResample = 1
};

enum class ScaleType : int
{
    Major = 0,
    NaturalMinor,
    HarmonicMinor,
    MelodicMinor,
    Dorian,
    Phrygian,
    Lydian,
    Mixolydian,
    MajorPentatonic,
    MinorPentatonic,
    Blues,
    Chromatic,
    Count
};

struct ScaleDefinition
{
    const char* name;
    std::array<bool, 12> degrees; // pitch classes relative to root (0..11)
};

inline const std::array<const char*, 12>& getNoteNames()
{
    static const std::array<const char*, 12> kNames = {
        "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
    };
    return kNames;
}

inline const ScaleDefinition& getScaleDefinition(ScaleType type)
{
    static const std::array<ScaleDefinition, static_cast<size_t>(ScaleType::Count)> kScales = {{
        { "Major (Ionian)",          { 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1 } },
        { "Natural Minor (Aeolian)", { 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0 } },
        { "Harmonic Minor",          { 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 0, 1 } },
        { "Melodic Minor",           { 1, 0, 1, 1, 0, 1, 0, 1, 0, 1, 0, 1 } },
        { "Dorian",                  { 1, 0, 1, 1, 0, 1, 0, 1, 0, 1, 1, 0 } },
        { "Phrygian",                { 1, 1, 0, 1, 0, 1, 0, 1, 1, 0, 1, 0 } },
        { "Lydian",                  { 1, 0, 1, 0, 1, 0, 1, 1, 0, 1, 0, 1 } },
        { "Mixolydian",              { 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 1, 0 } },
        { "Major Pentatonic",        { 1, 0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 0 } },
        { "Minor Pentatonic",        { 1, 0, 0, 1, 0, 1, 0, 1, 0, 0, 1, 0 } },
        { "Blues",                   { 1, 0, 0, 1, 0, 1, 1, 1, 0, 0, 1, 0 } },
        { "Chromatic (Transpose)",   { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 } }
    }};
    int idx = std::clamp(static_cast<int>(type), 0, static_cast<int>(ScaleType::Count) - 1);
    return kScales[static_cast<size_t>(idx)];
}

struct AudioData
{
    double sampleRate = 44100.0;
    std::vector<std::vector<float>> channels; // channels[ch][sample]

    int getNumChannels() const { return static_cast<int>(channels.size()); }
    int getNumSamples() const { return channels.empty() ? 0 : static_cast<int>(channels[0].size()); }
    bool isEmpty() const { return getNumChannels() == 0 || getNumSamples() == 0; }
    double getDurationSeconds() const { return sampleRate > 0.0 ? static_cast<double>(getNumSamples()) / sampleRate : 0.0; }

    void clear()
    {
        channels.clear();
        sampleRate = 44100.0;
    }
};

struct ChopSlice
{
    int startSample = 0;
    int endSample = 0;
    int midiNote = 36; // C1 upward
    float peakStrength = 1.0f;
};

struct KeyEstimate
{
    int rootNote = 0; // 0 = C .. 11 = B
    bool isMinor = false;
    float confidence = 0.0f;

    std::string getLabel() const
    {
        const auto& names = getNoteNames();
        return std::string(names[static_cast<size_t>(std::clamp(rootNote, 0, 11))])
            + (isMinor ? " Minor" : " Major");
    }
};

struct BeatAnalysisResult
{
    double estimatedBPM = 120.0;
    std::vector<ChopSlice> slices;
    std::vector<float> onsetEnvelope;
};

struct TempoScaleParams
{
    double sourceBPM = 120.0;
    double targetBPM = 120.0;
    bool enableTempoSync = true;
    double speedMultiplier = 1.0; // 0.5x, 1.0x, 2.0x
    SyncMode syncMode = SyncMode::PitchLockWSOLA;

    int sourceRoot = 0;
    int targetRoot = 0;
    ScaleType targetScale = ScaleType::NaturalMinor;
    bool enableScaleChange = true;
    float scaleStrength = 1.0f; // 0..1
    int octaveShift = 0;        // -1, 0, +1
};

// ============================================================================
// Pure C++17 Iterative Radix-2 Cooley-Tukey FFT
// ============================================================================
class SimpleFFT
{
public:
    static void fft(std::vector<std::complex<double>>& data, bool inverse)
    {
        const size_t n = data.size();
        if (n <= 1) return;

        // Bit-reversal permutation
        for (size_t i = 1, j = 0; i < n; ++i)
        {
            size_t bit = n >> 1;
            for (; j & bit; bit >>= 1)
                j ^= bit;
            j ^= bit;
            if (i < j)
                std::swap(data[i], data[j]);
        }

        for (size_t len = 2; len <= n; len <<= 1)
        {
            const double angle = (inverse ? kTwoPi : -kTwoPi) / static_cast<double>(len);
            const std::complex<double> wlen(std::cos(angle), std::sin(angle));

            for (size_t i = 0; i < n; i += len)
            {
                std::complex<double> w(1.0, 0.0);
                const size_t half = len >> 1;
                for (size_t j = 0; j < half; ++j)
                {
                    const auto u = data[i + j];
                    const auto v = data[i + j + half] * w;
                    data[i + j] = u + v;
                    data[i + j + half] = u - v;
                    w *= wlen;
                }
            }
        }

        if (inverse)
        {
            const double invN = 1.0 / static_cast<double>(n);
            for (auto& x : data)
                x *= invN;
        }
    }
};

// ============================================================================
// DSP Utility Helpers
// ============================================================================
inline std::vector<float> makeMonoMix(const AudioData& audio)
{
    const int n = audio.getNumSamples();
    const int chCount = audio.getNumChannels();
    std::vector<float> mono(static_cast<size_t>(n), 0.0f);
    if (n == 0 || chCount == 0) return mono;

    const float invCh = 1.0f / static_cast<float>(chCount);
    for (int ch = 0; ch < chCount; ++ch)
    {
        const auto& src = audio.channels[static_cast<size_t>(ch)];
        for (int i = 0; i < n; ++i)
            mono[static_cast<size_t>(i)] += src[static_cast<size_t>(i)] * invCh;
    }
    return mono;
}

inline int snapToZeroCrossing(const std::vector<float>& mono, int sampleIndex, int searchRadius = 256)
{
    const int n = static_cast<int>(mono.size());
    if (n < 4 || sampleIndex <= 0 || sampleIndex >= n - 1)
        return std::clamp(sampleIndex, 0, std::max(0, n - 1));

    const int start = std::max(1, sampleIndex - searchRadius);
    const int end = std::min(n - 2, sampleIndex + searchRadius);

    int bestIdx = sampleIndex;
    int bestDist = searchRadius + 1;

    for (int i = start; i <= end; ++i)
    {
        float prev = mono[static_cast<size_t>(i - 1)];
        float curr = mono[static_cast<size_t>(i)];
        if ((prev <= 0.0f && curr > 0.0f) || (prev >= 0.0f && curr < 0.0f))
        {
            int dist = std::abs(i - sampleIndex);
            if (dist < bestDist)
            {
                bestDist = dist;
                bestIdx = i;
            }
        }
    }
    return bestIdx;
}

inline double wrapPhase(double phase)
{
    phase = std::fmod(phase + kPi, kTwoPi);
    if (phase < 0.0) phase += kTwoPi;
    return phase - kPi;
}

inline double snapMidiToScale(double midiNote, int targetRoot, ScaleType scaleType, float strength)
{
    if (scaleType == ScaleType::Chromatic || strength <= 0.001f)
        return midiNote;

    const auto& def = getScaleDefinition(scaleType);
    const int baseOctave = static_cast<int>(std::floor(midiNote / 12.0));
    double bestNote = midiNote;
    double bestDist = 1000.0;

    for (int oct = baseOctave - 1; oct <= baseOctave + 1; ++oct)
    {
        for (int deg = 0; deg < 12; ++deg)
        {
            if (!def.degrees[static_cast<size_t>(deg)])
                continue;

            int pc = (targetRoot + deg) % 12;
            double candidate = static_cast<double>(oct * 12 + pc);
            double dist = std::abs(candidate - midiNote);
            if (dist < bestDist)
            {
                bestDist = dist;
                bestNote = candidate;
            }
        }
    }

    return midiNote + (bestNote - midiNote) * static_cast<double>(std::clamp(strength, 0.0f, 1.0f));
}

// ============================================================================
// 1. Spectral Flux Onset & Beat Detection + BPM Estimation
// ============================================================================
inline BeatAnalysisResult analyzeBeatsAndChop(
    const AudioData& audio,
    float sensitivity,          // 0.0 (fewest beats) .. 1.0 (most sensitive)
    float minSliceMs,           // minimum slice duration in ms (e.g. 120 ms)
    BeatGridMode mode,
    bool snapZeroCross,
    int maxSlices = 64)
{
    BeatAnalysisResult result;
    if (audio.isEmpty())
        return result;

    const auto mono = makeMonoMix(audio);
    const int numSamples = static_cast<int>(mono.size());
    const double sr = audio.sampleRate > 0.0 ? audio.sampleRate : 44100.0;

    constexpr int fftSize = 1024;
    constexpr int hopSize = 256;
    const int numFrames = std::max(1, (numSamples - fftSize) / hopSize + 1);

    std::vector<double> window(fftSize);
    for (int i = 0; i < fftSize; ++i)
        window[static_cast<size_t>(i)] = 0.5 * (1.0 - std::cos(kTwoPi * i / (fftSize - 1)));

    std::vector<std::complex<double>> frame(fftSize);
    std::vector<double> prevMag(fftSize / 2 + 1, 0.0);
    std::vector<float> flux(static_cast<size_t>(numFrames), 0.0f);

    for (int f = 0; f < numFrames; ++f)
    {
        const int offset = f * hopSize;
        for (int i = 0; i < fftSize; ++i)
        {
            int idx = offset + i;
            double s = (idx < numSamples) ? static_cast<double>(mono[static_cast<size_t>(idx)]) : 0.0;
            frame[static_cast<size_t>(i)] = std::complex<double>(s * window[static_cast<size_t>(i)], 0.0);
        }

        SimpleFFT::fft(frame, false);

        double sumFlux = 0.0;
        for (int k = 1; k <= fftSize / 2; ++k)
        {
            double mag = std::log1p(10.0 * std::abs(frame[static_cast<size_t>(k)]));
            double diff = mag - prevMag[static_cast<size_t>(k)];
            if (diff > 0.0)
            {
                // Emphasize low/mid kick-snare punch for AutoBeats, fuller spectrum for Transients
                double weight = (mode == BeatGridMode::AutoBeats && k < 48) ? 1.5 : 1.0;
                sumFlux += diff * weight;
            }
            prevMag[static_cast<size_t>(k)] = mag;
        }
        flux[static_cast<size_t>(f)] = static_cast<float>(sumFlux);
    }

    // Normalize flux envelope
    float maxFlux = 1e-6f;
    for (float v : flux)
        maxFlux = std::max(maxFlux, v);
    for (float& v : flux)
        v /= maxFlux;

    result.onsetEnvelope = flux;

    // --- Estimate BPM via onset envelope autocorrelation ---
    const double framesPerSec = sr / static_cast<double>(hopSize);
    const int minLag = std::max(1, static_cast<int>(std::round(framesPerSec * 60.0 / 185.0)));
    const int maxLag = std::min(numFrames / 2, static_cast<int>(std::round(framesPerSec * 60.0 / 60.0)));

    double bestBPM = 120.0;
    if (maxLag > minLag + 2 && numFrames > 16)
    {
        double bestScore = -1.0;
        for (int lag = minLag; lag <= maxLag; ++lag)
        {
            double corr = 0.0;
            int count = numFrames - lag;
            for (int i = 0; i < count; ++i)
                corr += static_cast<double>(flux[static_cast<size_t>(i)])
                      * static_cast<double>(flux[static_cast<size_t>(i + lag)]);

            corr /= static_cast<double>(std::max(1, count));

            // Gentle perceptual prior centered at 120 BPM to resolve half/double-time ambiguity
            double bpmCandidate = 60.0 * framesPerSec / static_cast<double>(lag);
            double logRatio = std::log2(bpmCandidate / 120.0);
            double prior = std::exp(-0.5 * (logRatio / 0.55) * (logRatio / 0.55));
            double score = corr * (0.75 + 0.25 * prior);

            if (score > bestScore)
            {
                bestScore = score;
                bestBPM = bpmCandidate;
            }
        }
        // Round to 0.5 BPM precision for clean DAW sync
        bestBPM = std::round(bestBPM * 2.0) * 0.5;
        bestBPM = std::clamp(bestBPM, 60.0, 190.0);
    }
    result.estimatedBPM = bestBPM;

    // --- Generate Chop Start Positions ---
    std::vector<int> sliceStarts;
    sliceStarts.push_back(0);

    if (mode == BeatGridMode::QuarterNotes || mode == BeatGridMode::EighthNotes || mode == BeatGridMode::SixteenthNotes)
    {
        double beatsPerSlice = 1.0;
        if (mode == BeatGridMode::EighthNotes) beatsPerSlice = 0.5;
        else if (mode == BeatGridMode::SixteenthNotes) beatsPerSlice = 0.25;

        double samplesPerSlice = (60.0 / result.estimatedBPM) * beatsPerSlice * sr;
        if (samplesPerSlice >= 64.0)
        {
            for (int idx = 1; idx < maxSlices; ++idx)
            {
                int pos = static_cast<int>(std::round(idx * samplesPerSlice));
                if (pos >= numSamples - 64) break;
                if (snapZeroCross) pos = snapToZeroCrossing(mono, pos);
                if (pos > sliceStarts.back() + 32)
                    sliceStarts.push_back(pos);
            }
        }
    }
    else
    {
        // Adaptive peak picking on spectral flux
        const int minGapFrames = std::max(1, static_cast<int>(std::round((minSliceMs * 0.001) * framesPerSec)));
        const int localWin = 8;
        const float sens = std::clamp(sensitivity, 0.0f, 1.0f);
        // Higher sensitivity -> lower threshold multiplier & floor
        const float mult = (mode == BeatGridMode::AutoBeats)
            ? (2.6f - sens * 1.55f)
            : (2.2f - sens * 1.45f);
        const float floorThresh = 0.24f - sens * 0.20f;

        int lastPeakFrame = -minGapFrames;
        for (int f = 2; f < numFrames - 2; ++f)
        {
            float v = flux[static_cast<size_t>(f)];
            if (v <= flux[static_cast<size_t>(f - 1)] || v < flux[static_cast<size_t>(f + 1)])
                continue;

            int wStart = std::max(0, f - localWin);
            int wEnd = std::min(numFrames - 1, f + localWin);
            float localMean = 0.0f;
            for (int k = wStart; k <= wEnd; ++k)
                localMean += flux[static_cast<size_t>(k)];
            localMean /= static_cast<float>(wEnd - wStart + 1);

            float threshold = std::max(floorThresh, localMean * mult);
            if (v >= threshold && (f - lastPeakFrame) >= minGapFrames)
            {
                int pos = f * hopSize;
                if (snapZeroCross)
                    pos = snapToZeroCrossing(mono, pos);

                if (pos > sliceStarts.back() + 64 && pos < numSamples - 64)
                {
                    sliceStarts.push_back(pos);
                    lastPeakFrame = f;
                    if (static_cast<int>(sliceStarts.size()) >= maxSlices)
                        break;
                }
            }
        }
    }

    // Build ChopSlice list
    result.slices.reserve(sliceStarts.size());
    for (size_t i = 0; i < sliceStarts.size(); ++i)
    {
        ChopSlice s;
        s.startSample = sliceStarts[i];
        s.endSample = (i + 1 < sliceStarts.size()) ? sliceStarts[i + 1] : numSamples;
        s.midiNote = 36 + static_cast<int>(i); // C1 upward
        int fIdx = std::clamp(s.startSample / hopSize, 0, numFrames - 1);
        s.peakStrength = flux[static_cast<size_t>(fIdx)];
        result.slices.push_back(s);
    }

    return result;
}

// ============================================================================
// 2. Chromagram + Krumhansl-Schmuckler Key & Scale Detection
// ============================================================================
inline KeyEstimate detectKeyAndScale(const AudioData& audio)
{
    KeyEstimate est;
    if (audio.isEmpty()) return est;

    const auto mono = makeMonoMix(audio);
    const int numSamples = static_cast<int>(mono.size());
    const double sr = audio.sampleRate > 0.0 ? audio.sampleRate : 44100.0;

    constexpr int fftSize = 4096;
    constexpr int hopSize = 2048;
    const int numFrames = std::max(1, (numSamples - fftSize) / hopSize + 1);

    std::vector<double> window(fftSize);
    for (int i = 0; i < fftSize; ++i)
        window[static_cast<size_t>(i)] = 0.5 * (1.0 - std::cos(kTwoPi * i / (fftSize - 1)));

    std::array<double, 12> chroma{};
    std::vector<std::complex<double>> frame(fftSize);

    const int maxFramesToAnalyze = std::min(numFrames, 120);
    const int frameStep = std::max(1, numFrames / maxFramesToAnalyze);

    for (int f = 0; f < numFrames; f += frameStep)
    {
        const int offset = f * hopSize;
        for (int i = 0; i < fftSize; ++i)
        {
            int idx = offset + i;
            double s = (idx < numSamples) ? static_cast<double>(mono[static_cast<size_t>(idx)]) : 0.0;
            frame[static_cast<size_t>(i)] = std::complex<double>(s * window[static_cast<size_t>(i)], 0.0);
        }

        SimpleFFT::fft(frame, false);

        for (int k = 1; k < fftSize / 2; ++k)
        {
            double freq = static_cast<double>(k) * sr / static_cast<double>(fftSize);
            if (freq < 65.0 || freq > 2100.0) continue;

            double mag = std::abs(frame[static_cast<size_t>(k)]);
            double midi = 69.0 + 12.0 * std::log2(freq / 440.0);
            int pc = (static_cast<int>(std::round(midi)) % 12 + 12) % 12;
            chroma[static_cast<size_t>(pc)] += mag * mag;
        }
    }

    double sumChroma = std::accumulate(chroma.begin(), chroma.end(), 0.0);
    if (sumChroma <= 1e-12)
        return est;
    for (double& c : chroma)
        c /= sumChroma;

    // Krumhansl-Schmuckler tonal profiles
    static constexpr std::array<double, 12> kMajorProfile = {
        6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88
    };
    static constexpr std::array<double, 12> kMinorProfile = {
        6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17
    };

    auto pearson = [](const std::array<double, 12>& a, const std::array<double, 12>& b, int shift) -> double
    {
        double meanA = 0.0, meanB = 0.0;
        for (int i = 0; i < 12; ++i)
        {
            meanA += a[static_cast<size_t>((i + shift) % 12)];
            meanB += b[static_cast<size_t>(i)];
        }
        meanA /= 12.0;
        meanB /= 12.0;

        double num = 0.0, denA = 0.0, denB = 0.0;
        for (int i = 0; i < 12; ++i)
        {
            double da = a[static_cast<size_t>((i + shift) % 12)] - meanA;
            double db = b[static_cast<size_t>(i)] - meanB;
            num += da * db;
            denA += da * da;
            denB += db * db;
        }
        double denom = std::sqrt(denA * denB);
        return denom > 1e-12 ? (num / denom) : 0.0;
    };

    double bestCorr = -2.0;
    for (int root = 0; root < 12; ++root)
    {
        double cMaj = pearson(chroma, kMajorProfile, root);
        if (cMaj > bestCorr)
        {
            bestCorr = cMaj;
            est.rootNote = root;
            est.isMinor = false;
        }
        double cMin = pearson(chroma, kMinorProfile, root);
        if (cMin > bestCorr)
        {
            bestCorr = cMin;
            est.rootNote = root;
            est.isMinor = true;
        }
    }

    est.confidence = static_cast<float>(std::clamp((bestCorr + 1.0) * 0.5, 0.0, 1.0));
    return est;
}

// ============================================================================
// 3. Stereo WSOLA Time-Stretcher (Pitch-Preserving Tempo Sync)
// ============================================================================
inline AudioData timeStretchWSOLA(const AudioData& input, double stretchFactor)
{
    AudioData out;
    out.sampleRate = input.sampleRate;
    if (input.isEmpty()) return out;

    stretchFactor = std::clamp(stretchFactor, 0.25, 4.0);
    if (std::abs(stretchFactor - 1.0) < 0.002)
        return input;

    const int numChannels = input.getNumChannels();
    const int inSamples = input.getNumSamples();
    const int outSamples = std::max(1, static_cast<int>(std::round(inSamples * stretchFactor)));

    const auto mono = makeMonoMix(input);
    const int winSize = std::clamp(static_cast<int>(std::round(input.sampleRate * 0.040)), 512, 2048);
    const int synHop = winSize / 2;
    const int searchRange = winSize / 4;

    std::vector<float> hann(static_cast<size_t>(winSize));
    for (int i = 0; i < winSize; ++i)
        hann[static_cast<size_t>(i)] = 0.5f * (1.0f - std::cos(static_cast<float>(kTwoPi * i / (winSize - 1))));

    out.channels.assign(static_cast<size_t>(numChannels), std::vector<float>(static_cast<size_t>(outSamples), 0.0f));
    std::vector<float> norm(static_cast<size_t>(outSamples), 0.0f);

    int prevAnalysisPos = 0;
    for (int outPos = 0; outPos < outSamples; outPos += synHop)
    {
        const int targetInPos = static_cast<int>(std::round(static_cast<double>(outPos) / stretchFactor));
        int bestInPos = std::clamp(targetInPos, 0, std::max(0, inSamples - 1));

        // Match overlap region with the natural continuation of the previous analysis frame
        if (outPos > 0 && inSamples > winSize)
        {
            const int naturalRef = prevAnalysisPos + synHop;
            if (naturalRef + synHop < inSamples)
            {
                const int minSearch = std::max(0, targetInPos - searchRange);
                const int maxSearch = std::min(inSamples - winSize, targetInPos + searchRange);
                double bestCorr = -1e18;

                for (int cand = minSearch; cand <= maxSearch; cand += 2)
                {
                    double dot = 0.0, e1 = 1e-9, e2 = 1e-9;
                    for (int k = 0; k < synHop; k += 2)
                    {
                        double a = mono[static_cast<size_t>(naturalRef + k)];
                        double b = mono[static_cast<size_t>(cand + k)];
                        dot += a * b;
                        e1 += a * a;
                        e2 += b * b;
                    }
                    double ncc = dot / std::sqrt(e1 * e2);
                    if (ncc > bestCorr)
                    {
                        bestCorr = ncc;
                        bestInPos = cand;
                    }
                }
            }
        }

        prevAnalysisPos = bestInPos;

        for (int i = 0; i < winSize; ++i)
        {
            int dstIdx = outPos + i;
            if (dstIdx >= outSamples) break;
            int srcIdx = bestInPos + i;
            float w = hann[static_cast<size_t>(i)];
            norm[static_cast<size_t>(dstIdx)] += w;

            if (srcIdx >= 0 && srcIdx < inSamples)
            {
                for (int ch = 0; ch < numChannels; ++ch)
                    out.channels[static_cast<size_t>(ch)][static_cast<size_t>(dstIdx)] +=
                        input.channels[static_cast<size_t>(ch)][static_cast<size_t>(srcIdx)] * w;
            }
        }
    }

    for (int i = 0; i < outSamples; ++i)
    {
        float nVal = norm[static_cast<size_t>(i)];
        if (nVal > 1e-5f)
        {
            float inv = 1.0f / nVal;
            for (int ch = 0; ch < numChannels; ++ch)
                out.channels[static_cast<size_t>(ch)][static_cast<size_t>(i)] *= inv;
        }
    }

    return out;
}

// ============================================================================
// 4. Cubic Hermite Tape Resampler (Classic MPC / Vinyl Tempo Sync Mode)
// ============================================================================
inline AudioData resampleCubic(const AudioData& input, double stretchFactor)
{
    AudioData out;
    out.sampleRate = input.sampleRate;
    if (input.isEmpty()) return out;

    stretchFactor = std::clamp(stretchFactor, 0.25, 4.0);
    const int numChannels = input.getNumChannels();
    const int inSamples = input.getNumSamples();
    const int outSamples = std::max(1, static_cast<int>(std::round(inSamples * stretchFactor)));

    out.channels.assign(static_cast<size_t>(numChannels), std::vector<float>(static_cast<size_t>(outSamples), 0.0f));

    for (int ch = 0; ch < numChannels; ++ch)
    {
        const auto& src = input.channels[static_cast<size_t>(ch)];
        auto& dst = out.channels[static_cast<size_t>(ch)];

        for (int i = 0; i < outSamples; ++i)
        {
            double pos = static_cast<double>(i) / stretchFactor;
            int idx = static_cast<int>(std::floor(pos));
            double frac = pos - static_cast<double>(idx);

            auto sampleAt = [&](int k) -> double {
                return src[static_cast<size_t>(std::clamp(k, 0, inSamples - 1))];
            };

            double y0 = sampleAt(idx - 1);
            double y1 = sampleAt(idx);
            double y2 = sampleAt(idx + 1);
            double y3 = sampleAt(idx + 2);

            double c0 = y1;
            double c1 = 0.5 * (y2 - y0);
            double c2 = y0 - 2.5 * y1 + 2.0 * y2 - 0.5 * y3;
            double c3 = 0.5 * (y3 - y0) + 1.5 * (y1 - y2);

            dst[static_cast<size_t>(i)] = static_cast<float>(((c3 * frac + c2) * frac + c1) * frac + c0);
        }
    }
    return out;
}

// ============================================================================
// 5. Scale-Aware Phase Vocoder (Key Transpose + Musical Scale Retuning)
// ============================================================================
inline AudioData pitchAndScaleShiftPV(
    const AudioData& input,
    double semitoneShift,
    int targetRoot,
    ScaleType targetScale,
    float scaleStrength)
{
    if (input.isEmpty())
        return input;

    const bool needsScaleSnap = (targetScale != ScaleType::Chromatic && scaleStrength > 0.001f);
    if (std::abs(semitoneShift) < 0.01 && !needsScaleSnap)
        return input;

    AudioData out;
    out.sampleRate = input.sampleRate;
    const int numChannels = input.getNumChannels();
    const int numSamples = input.getNumSamples();
    const double sr = input.sampleRate > 0.0 ? input.sampleRate : 44100.0;

    constexpr int fftSize = 2048;
    constexpr int hopSize = 512;
    constexpr int numBins = fftSize / 2 + 1;

    std::vector<double> window(fftSize);
    for (int i = 0; i < fftSize; ++i)
        window[static_cast<size_t>(i)] = 0.5 * (1.0 - std::cos(kTwoPi * i / (fftSize - 1)));

    const double freqPerBin = sr / static_cast<double>(fftSize);
    const double expectPhaseAdv = kTwoPi * static_cast<double>(hopSize) / static_cast<double>(fftSize);

    out.channels.assign(static_cast<size_t>(numChannels), std::vector<float>(static_cast<size_t>(numSamples), 0.0f));

    for (int ch = 0; ch < numChannels; ++ch)
    {
        const auto& src = input.channels[static_cast<size_t>(ch)];
        auto& dst = out.channels[static_cast<size_t>(ch)];
        std::vector<double> winSum(static_cast<size_t>(numSamples), 0.0);

        std::vector<double> lastPhase(numBins, 0.0);
        std::vector<double> sumPhase(numBins, 0.0);
        std::vector<std::complex<double>> fftBuf(fftSize);
        std::vector<double> anaMag(numBins);
        std::vector<double> anaFreq(numBins);
        std::vector<double> synMag(numBins);
        std::vector<double> synFreq(numBins);

        for (int pos = 0; pos < numSamples; pos += hopSize)
        {
            // Analysis window
            for (int i = 0; i < fftSize; ++i)
            {
                int idx = pos + i - fftSize / 2;
                double s = (idx >= 0 && idx < numSamples) ? static_cast<double>(src[static_cast<size_t>(idx)]) : 0.0;
                fftBuf[static_cast<size_t>(i)] = std::complex<double>(s * window[static_cast<size_t>(i)], 0.0);
            }

            SimpleFFT::fft(fftBuf, false);

            for (int k = 0; k < numBins; ++k)
            {
                double mag = std::abs(fftBuf[static_cast<size_t>(k)]);
                double phase = std::arg(fftBuf[static_cast<size_t>(k)]);

                double dPhase = phase - lastPhase[static_cast<size_t>(k)];
                lastPhase[static_cast<size_t>(k)] = phase;
                dPhase -= static_cast<double>(k) * expectPhaseAdv;
                dPhase = wrapPhase(dPhase);

                double binDev = dPhase / expectPhaseAdv;
                double trueFreq = (static_cast<double>(k) + binDev) * freqPerBin;

                anaMag[static_cast<size_t>(k)] = mag;
                anaFreq[static_cast<size_t>(k)] = std::max(0.0, trueFreq);
            }

            std::fill(synMag.begin(), synMag.end(), 0.0);
            std::fill(synFreq.begin(), synFreq.end(), 0.0);

            for (int k = 1; k < numBins - 1; ++k)
            {
                double fIn = anaFreq[static_cast<size_t>(k)];
                double ratio = std::pow(2.0, semitoneShift / 12.0);

                // Apply scale-degree quantization to harmonic musical band (65 Hz - 4200 Hz)
                if (needsScaleSnap && fIn >= 65.0 && fIn <= 4200.0)
                {
                    double midiIn = 69.0 + 12.0 * std::log2(fIn / 440.0);
                    double transposedMidi = midiIn + semitoneShift;
                    double snappedMidi = snapMidiToScale(transposedMidi, targetRoot, targetScale, scaleStrength);
                    double fOut = 440.0 * std::pow(2.0, (snappedMidi - 69.0) / 12.0);
                    ratio = fOut / fIn;
                }

                int destBin = static_cast<int>(std::round(static_cast<double>(k) * ratio));
                if (destBin >= 1 && destBin < numBins - 1)
                {
                    double mag = anaMag[static_cast<size_t>(k)];
                    if (mag > synMag[static_cast<size_t>(destBin)])
                        synFreq[static_cast<size_t>(destBin)] = fIn * ratio;
                    synMag[static_cast<size_t>(destBin)] += mag;
                }
            }

            // Synthesis spectrum
            fftBuf[0] = std::complex<double>(0.0, 0.0);
            fftBuf[fftSize / 2] = std::complex<double>(0.0, 0.0);

            for (int k = 1; k < numBins - 1; ++k)
            {
                double mag = synMag[static_cast<size_t>(k)];
                double fOut = synFreq[static_cast<size_t>(k)];
                double binDev = (fOut / freqPerBin) - static_cast<double>(k);
                double dPhase = (static_cast<double>(k) + binDev) * expectPhaseAdv;
                sumPhase[static_cast<size_t>(k)] = wrapPhase(sumPhase[static_cast<size_t>(k)] + dPhase);

                double ph = sumPhase[static_cast<size_t>(k)];
                std::complex<double> val(mag * std::cos(ph), mag * std::sin(ph));
                fftBuf[static_cast<size_t>(k)] = val;
                fftBuf[static_cast<size_t>(fftSize - k)] = std::conj(val);
            }

            SimpleFFT::fft(fftBuf, true);

            for (int i = 0; i < fftSize; ++i)
            {
                int idx = pos + i - fftSize / 2;
                if (idx >= 0 && idx < numSamples)
                {
                    double w = window[static_cast<size_t>(i)];
                    dst[static_cast<size_t>(idx)] += static_cast<float>(fftBuf[static_cast<size_t>(i)].real() * w);
                    winSum[static_cast<size_t>(idx)] += w * w;
                }
            }
        }

        // Normalize overlap-add gain and guard peaks
        float peak = 0.0f;
        for (int i = 0; i < numSamples; ++i)
        {
            if (winSum[static_cast<size_t>(i)] > 1e-6)
                dst[static_cast<size_t>(i)] = static_cast<float>(dst[static_cast<size_t>(i)] / winSum[static_cast<size_t>(i)]);
            peak = std::max(peak, std::abs(dst[static_cast<size_t>(i)]));
        }
        if (peak > 0.98f)
        {
            float scale = 0.98f / peak;
            for (float& s : dst)
                s *= scale;
        }
    }

    return out;
}

// ============================================================================
// 6. Full Tab-2 Pipeline: Tempo Sync (1-Click) + Key & Scale Retuning
// ============================================================================
inline AudioData processTempoAndScale(const AudioData& input, const TempoScaleParams& params)
{
    if (input.isEmpty())
        return input;

    AudioData working = input;

    // 1) Key & Scale retuning (pitch shift + scale-degree quantization)
    if (params.enableScaleChange)
    {
        int rawDiff = (params.targetRoot - params.sourceRoot) % 12;
        if (rawDiff > 6) rawDiff -= 12;
        if (rawDiff < -6) rawDiff += 12;
        double semitones = static_cast<double>(rawDiff + params.octaveShift * 12);

        working = pitchAndScaleShiftPV(
            working,
            semitones,
            params.targetRoot,
            params.targetScale,
            params.scaleStrength);
    }

    // 2) Tempo sync to project BPM
    if (params.enableTempoSync && params.sourceBPM > 10.0 && params.targetBPM > 10.0)
    {
        double effectiveTargetBPM = params.targetBPM * std::clamp(params.speedMultiplier, 0.25, 4.0);
        double stretchFactor = params.sourceBPM / effectiveTargetBPM;

        if (params.syncMode == SyncMode::PitchLockWSOLA)
            working = timeStretchWSOLA(working, stretchFactor);
        else
            working = resampleCubic(working, stretchFactor);
    }

    return working;
}

} // namespace solarchop
