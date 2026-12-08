#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
using juce::ParameterID;

constexpr int kVer = 1; // versión de los IDs: nunca se cambia, rompería los proyectos guardados

struct Def
{
    const char* id;
    const char* name;
    char kind;
    float mn, mx, df, sk, st;
    const char* suffix;
    bool mod;
};

constexpr Def kDefs[] = {
#define X(id, name, kind, mn, mx, df, sk, st, suf, mod) {#id, name, kind, mn, mx, df, sk, st, suf, mod},
    RDW_PARAMS(X)
#undef X
};
static_assert(sizeof(kDefs) / sizeof(kDefs[0]) == size_t(pid::COUNT), "tabla de parámetros incompleta");

bool isLfoRate(int d) { return d == pid::lfo1_rate || d == pid::lfo2_rate || d == pid::lfo3_rate; }

const char* const kSourceNames[rdw::kNumModSources] = {"LFO 1", "LFO 2", "LFO 3", "ENV", "VELOCITY", "MOD WHEEL", "MACRO 1", "MACRO 2"};
} // namespace

// ---------------------------------------------------------------- parámetros
juce::AudioProcessorValueTreeState::ParameterLayout RiddimWubProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (const auto& d : kDefs)
    {
        // Los textos están en UTF-8. Un const char* se leería como Latin-1 y "ó" saldría como "Ã³".
        const auto name = juce::String::fromUTF8(d.name);
        if (d.kind == 'F')
            layout.add(std::make_unique<juce::AudioParameterFloat>(
                ParameterID{d.id, kVer}, name, juce::NormalisableRange<float>(d.mn, d.mx, d.st, d.sk), d.df,
                juce::AudioParameterFloatAttributes().withLabel(juce::String::fromUTF8(d.suffix))));
        else if (d.kind == 'I')
            layout.add(std::make_unique<juce::AudioParameterInt>(ParameterID{d.id, kVer}, name, int(d.mn), int(d.mx), int(d.df)));
        else
            layout.add(std::make_unique<juce::AudioParameterBool>(ParameterID{d.id, kVer}, name, d.df > 0.5f));
    }
    return layout;
}

const char* RiddimWubProcessor::paramId(int index) { return kDefs[index].id; }

int RiddimWubProcessor::indexOf(const juce::String& id)
{
    for (int i = 0; i < pid::COUNT; ++i)
        if (id == kDefs[i].id)
            return i;
    return -1;
}

bool RiddimWubProcessor::isModulatable(int dest)
{
    return dest >= 0 && dest < pid::COUNT && (kDefs[dest].mod || isLfoRate(dest));
}

const char* RiddimWubProcessor::sourceName(int src)
{
    return (src >= 0 && src < rdw::kNumModSources) ? kSourceNames[src] : "";
}

RiddimWubProcessor::RiddimWubProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "RIDDIMWUB", createLayout())
{
    for (int i = 0; i < pid::COUNT; ++i)
    {
        ptr_[size_t(i)] = apvts.getRawParameterValue(kDefs[i].id);
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*>(apvts.getParameter(kDefs[i].id)))
            range_[size_t(i)] = rp->getNormalisableRange();
    }
    for (auto& l : shapes_)
        for (auto& v : l)
            v.store(0.0f);
    for (auto& a : ottMeter_)
        a.store(0.0f);
    for (auto& a : tap_)
        a.store(0.0f);
    for (auto& a : live_)
        a.store(0.0f);
    for (auto& a : livePhase_)
        a.store(0.0f);
    for (int i = 0; i < kFxCount; ++i)
        order_[size_t(i)].store(i);
    for (int i = 0; i < 3; ++i)
        fillShapePreset(i, 6); // por defecto triángulo que empieza abajo, como el LFO inicial de Vital
    for (int i = 0; i < 3; ++i)
        ms_.lfo[size_t(i)].setTable(shapes_[size_t(i)].data());
    engine_.setFx(&fx_);
}

// ---------------------------------------------------------------- lectura y modulación
void RiddimWubProcessor::readBase(float* v) const noexcept
{
    for (int i = 0; i < pid::COUNT; ++i)
        v[i] = ptr_[size_t(i)]->load(std::memory_order_relaxed);
}

float RiddimWubProcessor::modOne(int dest, const float* base, const float* src) const noexcept
{
    float delta = 0.0f;
    for (const auto& s : mod_[size_t(dest)])
    {
        const int sr = s.src.load(std::memory_order_relaxed);
        if (sr >= 0)
            delta += s.amount.load(std::memory_order_relaxed) * src[sr];
    }
    if (delta == 0.0f)
        return base[dest];
    const auto& r = range_[size_t(dest)];
    const float n = juce::jlimit(0.0f, 1.0f, r.convertTo0to1(base[dest]) + delta);
    return r.convertFrom0to1(n);
}

void RiddimWubProcessor::applyMods(const float* base, float* out, const float* src) const noexcept
{
    for (int i = 0; i < pid::COUNT; ++i)
        out[i] = (kDefs[i].mod || isLfoRate(i)) ? modOne(i, base, src) : base[i];
}

rdw::Params RiddimWubProcessor::toParams(const float* v) const noexcept
{
    const auto I = [&](int i) { return int(std::lround(v[i])); };
    rdw::Params p;
    p.master = v[pid::master];
    p.glideMs = v[pid::glide_ms];
    p.legato = v[pid::legato] > 0.5f;
    p.tableA = I(pid::oscA_table);
    p.tableB = I(pid::oscB_table);
    p.oscPos = v[pid::oscA_pos];
    p.oscLevel = v[pid::oscA_level];
    p.voices = I(pid::oscA_voices);
    p.detune = v[pid::oscA_detune];
    p.blend = v[pid::oscA_blend];
    p.spreadA = v[pid::oscA_stereo];
    p.spreadB = v[pid::oscB_stereo];
    p.warpA1 = v[pid::oscA_warp1];
    p.pitchA = v[pid::oscA_pitch];
    p.pitchB = v[pid::oscB_pitch];
    p.fmA = v[pid::oscA_fm];
    p.fmB = v[pid::oscB_fm];
    p.warpA2 = v[pid::oscA_warp2];
    p.warpB1 = v[pid::oscB_warp1];
    p.warpB2 = v[pid::oscB_warp2];
    p.tuneA = {I(pid::oscA_oct), I(pid::oscA_semi), v[pid::oscA_fine], v[pid::oscA_phase], v[pid::oscA_rand]};
    p.bPos = v[pid::oscB_pos];
    p.bLevel = v[pid::oscB_level];
    p.bVoices = I(pid::oscB_voices);
    p.bDetune = v[pid::oscB_detune];
    p.bBlend = v[pid::oscB_blend];
    p.tuneB = {I(pid::oscB_oct), I(pid::oscB_semi), v[pid::oscB_fine], v[pid::oscB_phase], v[pid::oscB_rand]};
    p.subLevel = v[pid::sub_level];
    p.subOct = I(pid::sub_octave); // desplazamiento en octavas respecto a la nota (-5..+3)
    p.subShape = I(pid::sub_shape);
    p.noiseLevel = v[pid::noise_level];
    p.noiseTone = v[pid::noise_tone];
    p.noiseType = I(pid::noise_type);
    p.shotLevel = v[pid::shot_level];
    p.shotDrop = v[pid::shot_drop];
    p.shotTime = v[pid::shot_time];
    p.shotBody = v[pid::shot_body];
    p.shotClick = v[pid::shot_click];
    p.shotHard = v[pid::shot_hard];
    p.shotOct = I(pid::shot_oct);
    p.shotClickMs = v[pid::shot_clicktime];
    p.pitchSub = v[pid::sub_pitch];
    for (int k = 0; k < 4; ++k)
    {
        p.pan[size_t(k)] = v[pid::mix_pan_a + k];
        p.mute[size_t(k)] = v[pid::mix_mute_a + k] > 0.5f;
        const float vd = v[pid::mix_vol_a + k]; // volumen de salida de cada fuente (aparte del Nivel, que se automatiza/modula)
        p.vol[size_t(k)] = vd <= -59.9f ? 0.0f : std::pow(10.0f, vd / 20.0f);
    }
    const auto flt = [&](rdw::FilterParams& o, int b) {
        o.on = v[b] > 0.5f;
        o.type = I(b + 1);
        o.cutoff = v[b + 2];
        o.res = v[b + 3];
        o.drive = v[b + 4];
        o.mix = v[b + 5];
        o.vowel = v[b + 6];
    };
    flt(p.f1, pid::flt1_on);
    flt(p.f2, pid::flt2_on);
    p.parallel = v[pid::flt_parallel] > 0.5f;
    p.subDirect = v[pid::sub_direct] > 0.5f;
    p.subDry = v[pid::sub_dry] > 0.5f;
    p.subBass.on = v[pid::sub_rb_on] > 0.5f;
    p.subBass.freqHz = v[pid::sub_rb_freq];
    p.subBass.intensityDb = v[pid::sub_rb_int];
    p.subBass.original = v[pid::sub_rb_orig] > 0.5f;
    p.subBass.gainDb = v[pid::sub_rb_gain];
    p.attackMs = v[pid::amp_attack_ms];
    p.decayMs = v[pid::amp_decay_ms];
    p.sustain = v[pid::amp_sustain];
    p.releaseMs = v[pid::amp_release_ms];
    return p;
}

rdw::FxParams RiddimWubProcessor::toFx(const float* v) const noexcept
{
    const auto I = [&](int i) { return int(std::lround(v[i])); };
    const auto B = [&](int i) { return v[i] > 0.5f; };
    rdw::FxParams f;
    f.dist = {B(pid::fx_dist_on), I(pid::fx_dist_mode), v[pid::fx_dist_drive], v[pid::fx_dist_mix]};
    f.ott = {B(pid::fx_ott_on), v[pid::fx_ott_depth], v[pid::fx_ott_time], v[pid::fx_ott_mix], v[pid::fx_ott_up], v[pid::fx_ott_down], v[pid::fx_ott_out], v[pid::fx_ott_thresh], v[pid::fx_ott_atk], v[pid::fx_ott_rel], v[pid::fx_ott_xlow], v[pid::fx_ott_xhigh], v[pid::fx_ott_in], B(pid::fx_ott_multi)};
    f.eq = {B(pid::fx_eq_on), v[pid::fx_eq_low], v[pid::fx_eq_mid], v[pid::fx_eq_midfreq], v[pid::fx_eq_high]};
    f.flt = {B(pid::fx_flt_on), I(pid::fx_flt_type), v[pid::fx_flt_cutoff], v[pid::fx_flt_res], v[pid::fx_flt_mix]};
    f.shift = {B(pid::fx_shift_on), v[pid::fx_shift_hz], v[pid::fx_shift_mix]};
    f.chorus = {B(pid::fx_chorus_on), v[pid::fx_chorus_rate], v[pid::fx_chorus_depth], v[pid::fx_chorus_mix]};
    f.flanger = {B(pid::fx_flanger_on), v[pid::fx_flanger_rate], v[pid::fx_flanger_depth], v[pid::fx_flanger_fb], v[pid::fx_flanger_mix]};
    f.phaser = {B(pid::fx_phaser_on), v[pid::fx_phaser_rate], v[pid::fx_phaser_depth], v[pid::fx_phaser_fb], v[pid::fx_phaser_mix]};
    f.delay = {B(pid::fx_delay_on), I(pid::fx_delay_div), v[pid::fx_delay_fb], v[pid::fx_delay_mix], B(pid::fx_delay_ping)};
    f.reverb = {B(pid::fx_reverb_on),         v[pid::fx_reverb_size], v[pid::fx_reverb_damp], v[pid::fx_reverb_mix], v[pid::fx_reverb_decay],
                v[pid::fx_reverb_pre], v[pid::fx_reverb_diff], v[pid::fx_reverb_mod]};
    f.mbdist = {B(pid::fx_mb_on), I(pid::fx_mb_mode), v[pid::fx_mb_low], v[pid::fx_mb_mid], v[pid::fx_mb_high], v[pid::fx_mb_xlow], v[pid::fx_mb_xhigh], v[pid::fx_mb_mix]};
    f.crush = {B(pid::fx_crush_on), v[pid::fx_crush_bits], v[pid::fx_crush_rate], v[pid::fx_crush_mix]};
    f.clip = {B(pid::fx_clip_on), v[pid::fx_clip_drive], v[pid::fx_clip_ceil], I(pid::fx_clip_type), v[pid::fx_clip_mix]};
    for (size_t i = 0; i < size_t(rdw::FxParams::kCount); ++i)
        f.order[i] = order_[i].load(std::memory_order_relaxed);
    return f;
}

std::array<rdw::LfoParams, 3> RiddimWubProcessor::toLfo(const float* v, const float* src) const noexcept
{
    std::array<rdw::LfoParams, 3> out;
    for (int i = 0; i < 3; ++i)
    {
        const int b = pid::lfo1_rate + 9 * i;
        auto& o = out[size_t(i)];
        o.rateHz = modOne(b, v, src); // el Rate solo se mueve con Macros
        o.sync = v[b + 1] > 0.5f;
        o.div = int(std::lround(v[b + 2]));
        o.dot = v[b + 3] > 0.5f;
        o.trip = v[b + 4] > 0.5f;
        o.mode = int(std::lround(v[b + 5]));
        o.riseMs = v[b + 6];
        o.delayMs = v[b + 7];
        o.smooth = v[b + 8];
        o.anchor = v[pid::lfo1_anchor + i] > 0.5f;
        o.phase0 = v[pid::lfo1_phase + i];
    }
    return out;
}

// ---------------------------------------------------------------- audio
void RiddimWubProcessor::prepareToPlay(double sampleRate, int /*samplesPerBlock*/)
{
    sampleRate_ = sampleRate;
    float base[pid::COUNT];
    readBase(base);
    engine_.prepare(sampleRate, toParams(base));
    fx_.prepare(sampleRate);
    fx_.setParams(toFx(base));
    ms_.prepare(sampleRate);
    for (int i = 0; i < 3; ++i)
        ms_.lfo[size_t(i)].setTable(shapes_[size_t(i)].data());
    down_.reset();
}

bool RiddimWubProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void RiddimWubProcessor::step(const float* base, double bpm, int n, float* left, float* right) noexcept
{
    // Los macros que mueven el Rate del LFO se leen antes de avanzar las fuentes
    float srcNow[rdw::kNumModSources];
    for (int i = 0; i < rdw::kNumModSources; ++i)
        srcNow[i] = ms_.values[size_t(i)];
    srcNow[6] = ms_.macro[0];
    srcNow[7] = ms_.macro[1];
    const auto lp = toLfo(base, srcNow);
    ms_.env.setParams(base[pid::menv_attack_ms], base[pid::menv_decay_ms], base[pid::menv_sustain], base[pid::menv_release_ms]);
    ms_.advance(n, bpm, lp, ppq_);
    if (ppq_ >= 0.0)
        ppq_ += double(n) / sampleRate_ * bpm / 60.0;

    float v[pid::COUNT];
    applyMods(base, v, ms_.values.data());
    engine_.setParams(toParams(v));
    fx_.setParams(toFx(v));
    engine_.renderStereo(left, right, n);
    for (size_t b = 0; b < 3; ++b)
    {
        ottMeter_[b].store(fx_.ott().outInDb[b], std::memory_order_relaxed);
        ottMeter_[3 + b].store(fx_.ott().outGainDb[b], std::memory_order_relaxed);
    }
}

void RiddimWubProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const auto t0 = juce::Time::getHighResolutionTicks();

    const int numSamples = buffer.getNumSamples();
    buffer.clear();

    // Tempo del DAW; si no lo envía, 140 BPM
    double bpm = 140.0;
    hostPlaying_.store(false, std::memory_order_relaxed);
    ppq_ = -1.0; // sin posición del DAW (parado o sin DAW): el LFO corre libre y se reinicia con cada nota
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm())
                if (*b > 20.0)
                    bpm = *b;
            if (pos->getIsPlaying())
            {
                // Posición musical: primero la que da el DAW; si no la da, se calcula con el tiempo y el tempo
                if (auto q = pos->getPpqPosition())
                    ppq_ = *q;
                else if (auto t = pos->getTimeInSeconds())
                    ppq_ = *t * bpm / 60.0;
                else if (auto smp = pos->getTimeInSamples())
                    ppq_ = double(*smp) / sampleRate_ * bpm / 60.0;
            }
            hostPlaying_.store(pos->getIsPlaying(), std::memory_order_relaxed);
        }
    hostSynced_.store(ppq_ >= 0.0, std::memory_order_relaxed);
    fx_.setTempo(bpm);
    hostBpm_.store(bpm, std::memory_order_relaxed);

    float base[pid::COUNT];
    readBase(base);
    ms_.macro = {{base[pid::macro1], base[pid::macro2]}};

    float* left = buffer.getWritePointer(0);
    float* right = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : nullptr;

    // Se renderiza en tramos de 32 muestras: la modulación se calcula a ritmo de control
    const auto render = [&](int from, int to) {
        while (from < to)
        {
            const int m = std::min(32, to - from);
            step(base, bpm, m, left + from, right ? right + from : nullptr);
            from += m;
        }
    };

    juce::MidiBuffer merged;
    if (const int req = previewReq_.exchange(0); req == 1)
        merged.addEvent(juce::MidiMessage::noteOn(1, 36, 0.8f), 0);
    else if (req == 2)
        merged.addEvent(juce::MidiMessage::noteOff(1, 36), 0);
    merged.addEvents(midi, 0, numSamples, 0);

    int pos = 0;
    for (const auto meta : merged)
    {
        const auto msg = meta.getMessage();
        const int t = juce::jlimit(pos, numSamples, meta.samplePosition);
        if (t > pos)
        {
            render(pos, t);
            pos = t;
        }

        if (msg.isNoteOn())
        {
            const bool wasHeld = down_.any();
            down_.set(size_t(msg.getNoteNumber()));
            engine_.noteOn(msg.getNoteNumber(), msg.getFloatVelocity());
            ms_.velocity = msg.getFloatVelocity();
            if (!wasHeld || base[pid::legato] <= 0.5f)
            {
                float src[rdw::kNumModSources];
                for (int i = 0; i < rdw::kNumModSources; ++i)
                    src[i] = ms_.values[size_t(i)];
                const auto lp = toLfo(base, src);
                for (size_t i = 0; i < 3; ++i)
                    ms_.lfo[i].noteOn(lp[i], ppq_ >= 0.0 && lp[i].sync && lp[i].anchor);
                ms_.env.gateOn();
            }
        }
        else if (msg.isNoteOff())
        {
            down_.reset(size_t(msg.getNoteNumber()));
            engine_.noteOff(msg.getNoteNumber());
            if (!down_.any())
                ms_.env.gateOff();
        }
        else if (msg.isAllNotesOff() || msg.isAllSoundOff())
        {
            down_.reset();
            engine_.allNotesOff();
            ms_.env.gateOff();
        }
        else if (msg.isController() && msg.getControllerNumber() == 1)
            ms_.wheel = float(msg.getControllerValue()) / 127.0f;
    }
    if (pos < numSamples)
        render(pos, numSamples);

    for (int ch = 2; ch < buffer.getNumChannels(); ++ch)
        juce::FloatVectorOperations::copy(buffer.getWritePointer(ch), left, numSamples);

    {
        int w = tapPos_.load(std::memory_order_relaxed);
        for (int i = 0; i < numSamples; ++i)
        {
            tap_[size_t(w)].store(right ? 0.5f * (left[i] + right[i]) : left[i], std::memory_order_relaxed);
            w = (w + 1) % kTap;
        }
        tapPos_.store(w, std::memory_order_release);
    }

    if (numSamples > 0)
    {
        const double used = juce::Time::highResolutionTicksToSeconds(juce::Time::getHighResolutionTicks() - t0);
        const float load = float(used / (double(numSamples) / sampleRate_));
        cpu_.store(cpu_.load(std::memory_order_relaxed) * 0.9f + load * 0.1f, std::memory_order_relaxed);
    }
    for (size_t i = 0; i < live_.size(); ++i)
        live_[i].store(ms_.values[i], std::memory_order_relaxed);
    noteActive_.store(engine_.isActive(), std::memory_order_relaxed);
    for (size_t i = 0; i < 3; ++i)
        livePhase_[i].store(ms_.lfo[i].phase(), std::memory_order_relaxed);
}

juce::AudioProcessorEditor* RiddimWubProcessor::createEditor()
{
    return new RiddimWubEditor(*this);
}

// ---------------------------------------------------------------- matriz de modulación
bool RiddimWubProcessor::canAssign(int dest, int src) const
{
    if (!isModulatable(dest) || src < 0 || src >= rdw::kNumModSources)
        return false;
    if (isLfoRate(dest))
        return src == 6 || src == 7; // regla anti-bucles: solo un Macro puede mover un Rate
    return true;
}

int RiddimWubProcessor::assignMod(int dest, int src)
{
    if (!canAssign(dest, src))
        return -1;
    auto& slots = mod_[size_t(dest)];
    for (int s = 0; s < kSlots; ++s)
        if (slots[size_t(s)].src.load() == src)
            return s;
    for (int s = 0; s < kSlots; ++s)
        if (slots[size_t(s)].src.load() < 0)
        {
            slots[size_t(s)].amount.store(0.5f);
            slots[size_t(s)].src.store(src);
            syncExtraToState();
            sendChangeMessage();
            return s;
        }
    return -1; // máximo 2 fuentes por perilla
}

void RiddimWubProcessor::setModAmount(int dest, int slot, float amount)
{
    mod_[size_t(dest)][size_t(slot)].amount.store(juce::jlimit(-1.0f, 1.0f, amount));
    syncExtraToState();
    sendChangeMessage();
}

void RiddimWubProcessor::removeMod(int dest, int slot)
{
    auto& s = mod_[size_t(dest)][size_t(slot)];
    s.src.store(-1);
    s.amount.store(0.0f);
    syncExtraToState();
    sendChangeMessage();
}

ModEntry RiddimWubProcessor::getMod(int dest, int slot) const
{
    const auto& s = mod_[size_t(dest)][size_t(slot)];
    return {dest, slot, s.src.load(), s.amount.load()};
}

std::vector<ModEntry> RiddimWubProcessor::allMods() const
{
    std::vector<ModEntry> out;
    for (int d = 0; d < pid::COUNT; ++d)
        for (int s = 0; s < kSlots; ++s)
            if (mod_[size_t(d)][size_t(s)].src.load() >= 0)
                out.push_back(getMod(d, s));
    return out;
}

// ---------------------------------------------------------------- formas de LFO
float RiddimWubProcessor::presetShapeValue(int kind, int i)
{
    const double x = double(i) / double(kShapePoints);
    switch (kind)
    {
    case 0: return float(std::sin(2.0 * rdw::kPi * x));
    case 1: return float(std::asin(std::sin(2.0 * rdw::kPi * x)) * 2.0 / rdw::kPi);
    case 2: return float(-1.0 + 2.0 * x);
    case 3: return float(1.0 - 2.0 * x);
    case 4: return x < 0.5 ? 1.0f : -1.0f;
    case 6: return float(x < 0.5 ? -1.0 + 4.0 * x : 3.0 - 4.0 * x); // triángulo que empieza abajo
    default:
    {
        // Escalones al azar, siempre los mismos
        uint32_t h = uint32_t(i / 8) * 2654435761u + 12345u;
        h ^= h >> 15;
        h *= 2246822519u;
        h ^= h >> 13;
        return float(h & 0xffff) / 32767.5f - 1.0f;
    }
    }
}

float RiddimWubProcessor::evalNodes(const std::vector<ShapeNode>& n, float x) noexcept
{
    if (n.empty())
        return 0.0f;
    if (x <= n.front().x)
        return n.front().y;
    for (size_t j = 0; j + 1 < n.size(); ++j)
    {
        if (x < n[j + 1].x)
        {
            const float w = n[j + 1].x - n[j].x;
            const float t = w > 1.0e-6f ? (x - n[j].x) / w : 1.0f;
            return n[j].y + (n[j + 1].y - n[j].y) * std::pow(std::clamp(t, 0.0f, 1.0f), n[j].k);
        }
    }
    return n.back().y;
}

// Simplifica la tabla a pocos puntos (Ramer-Douglas-Peucker)
std::vector<RiddimWubProcessor::ShapeNode> RiddimWubProcessor::nodesFromTable(const float* table)
{
    constexpr int N = kShapePoints;
    std::vector<float> yv(N + 1);
    for (int i = 0; i <= N; ++i)
        yv[size_t(i)] = table[i % N];
    std::vector<char> keep(N + 1, 0);
    keep[0] = keep[N] = 1;
    constexpr float tol = 0.035f;
    std::vector<std::pair<int, int>> stack{{0, N}};
    while (!stack.empty())
    {
        const auto [a, b] = stack.back();
        stack.pop_back();
        float worst = 0.0f;
        int wi = -1;
        for (int i = a + 1; i < b; ++i)
        {
            const float t = float(i - a) / float(b - a);
            const float d = std::abs(yv[size_t(i)] - (yv[size_t(a)] + (yv[size_t(b)] - yv[size_t(a)]) * t));
            if (d > worst)
            {
                worst = d;
                wi = i;
            }
        }
        if (wi >= 0 && worst > tol)
        {
            keep[size_t(wi)] = 1;
            stack.push_back({a, wi});
            stack.push_back({wi, b});
        }
    }
    std::vector<ShapeNode> out;
    for (int i = 0; i <= N; ++i)
        if (keep[size_t(i)])
            out.push_back({float(i) / float(N), yv[size_t(i)], 1.0f});
    return out;
}

std::vector<RiddimWubProcessor::ShapeNode> RiddimWubProcessor::getNodes(int lfo)
{
    auto& v = nodes_[size_t(lfo)];
    if (!nodesValid_[size_t(lfo)] || v.size() < 2)
    {
        float t[kShapePoints];
        for (int i = 0; i < kShapePoints; ++i)
            t[i] = getShape(lfo, i);
        v = nodesFromTable(t);
        nodesValid_[size_t(lfo)] = true;
    }
    return v;
}

void RiddimWubProcessor::setNodes(int lfo, std::vector<ShapeNode> n)
{
    if (n.size() < 2)
        return;
    std::sort(n.begin(), n.end(), [](const ShapeNode& a, const ShapeNode& b) { return a.x < b.x; });
    n.front().x = 0.0f;
    n.back().x = 1.0f;
    for (auto& q : n)
    {
        q.y = juce::jlimit(-1.0f, 1.0f, q.y);
        q.k = juce::jlimit(0.1f, 10.0f, q.k);
    }
    for (int i = 0; i < kShapePoints; ++i)
        shapes_[size_t(lfo)][size_t(i)].store(juce::jlimit(-1.0f, 1.0f, evalNodes(n, float(i) / float(kShapePoints))));
    nodes_[size_t(lfo)] = std::move(n);
    nodesValid_[size_t(lfo)] = true;
}

void RiddimWubProcessor::fillShapePreset(int lfo, int kind)
{
    nodesValid_[size_t(lfo)] = false;
    for (int i = 0; i < kShapePoints; ++i)
        shapes_[size_t(lfo)][size_t(i)].store(presetShapeValue(kind, i));
    // Las formas básicas se guardan con pocos puntos limpios (y curvas), como en Serum/Vital
    switch (kind)
    {
    case 0: setNodes(lfo, {{0.0f, 0.0f, 0.5f}, {0.25f, 1.0f, 1.77f}, {0.5f, 0.0f, 0.5f}, {0.75f, -1.0f, 1.77f}, {1.0f, 0.0f, 1.0f}}); break;
    case 1: setNodes(lfo, {{0.0f, 0.0f, 1.0f}, {0.25f, 1.0f, 1.0f}, {0.75f, -1.0f, 1.0f}, {1.0f, 0.0f, 1.0f}}); break;
    case 2: setNodes(lfo, {{0.0f, -1.0f, 1.0f}, {1.0f, 1.0f, 1.0f}}); break;
    case 3: setNodes(lfo, {{0.0f, 1.0f, 1.0f}, {1.0f, -1.0f, 1.0f}}); break;
    case 4: setNodes(lfo, {{0.0f, 1.0f, 1.0f}, {0.5f, 1.0f, 1.0f}, {0.5f, -1.0f, 1.0f}, {1.0f, -1.0f, 1.0f}}); break;
    case 6: setNodes(lfo, {{0.0f, -1.0f, 1.0f}, {0.5f, 1.0f, 1.0f}, {1.0f, -1.0f, 1.0f}}); break;
    default: break;
    }
}

juce::String RiddimWubProcessor::shapeToString(int lfo) const
{
    juce::StringArray parts;
    for (int i = 0; i < kShapePoints; ++i)
        parts.add(juce::String(getShape(lfo, i), 3));
    return parts.joinIntoString(",");
}

bool RiddimWubProcessor::shapeFromString(int lfo, const juce::String& text)
{
    const auto parts = juce::StringArray::fromTokens(text, ",", "");
    if (parts.size() != kShapePoints)
        return false;
    for (int i = 0; i < kShapePoints; ++i)
        setShape(lfo, i, parts[i].getFloatValue());
    nodesValid_[size_t(lfo)] = false;
    return true;
}

void RiddimWubProcessor::commitShapes()
{
    syncExtraToState();
    sendChangeMessage();
}

// ---------------------------------------------------------------- orden de efectos
std::array<int, RiddimWubProcessor::kFxCount> RiddimWubProcessor::getFxOrder() const
{
    std::array<int, kFxCount> o{};
    for (size_t i = 0; i < size_t(kFxCount); ++i)
        o[i] = order_[i].load();
    return o;
}

void RiddimWubProcessor::swapFxSlots(int a, int b)
{
    if (a < 0 || a >= kFxCount || b < 0 || b >= kFxCount || a == b)
        return;
    const int x = order_[size_t(a)].load(), y = order_[size_t(b)].load();
    order_[size_t(a)].store(y);
    order_[size_t(b)].store(x);
    syncExtraToState();
    sendChangeMessage();
}

void RiddimWubProcessor::setFxPinned(int mask)
{
    fxPinned_.store(mask & ((1 << kFxCount) - 1));
    syncExtraToState();
    sendChangeMessage();
}

void RiddimWubProcessor::moveFx(int slot, int direction)
{
    const int other = slot + direction;
    if (slot < 0 || slot >= kFxCount || other < 0 || other >= kFxCount)
        return;
    const int a = order_[size_t(slot)].load(), b = order_[size_t(other)].load();
    order_[size_t(slot)].store(b);
    order_[size_t(other)].store(a);
    syncExtraToState();
    sendChangeMessage();
}

// ---------------------------------------------------------------- estado
void RiddimWubProcessor::syncExtraToState()
{
    juce::StringArray mods;
    for (const auto& e : allMods())
        mods.add(juce::String(kDefs[e.dest].id) + "," + juce::String(e.src) + "," + juce::String(e.amount, 4));
    apvts.state.setProperty("rdw_mod", mods.joinIntoString(";"), nullptr);
    for (int i = 0; i < 3; ++i)
    {
        apvts.state.setProperty("rdw_lfo" + juce::String(i + 1), shapeToString(i), nullptr);
        juce::StringArray nn;
        for (const auto& q : getNodes(i))
            nn.add(juce::String(q.x, 4) + "," + juce::String(q.y, 4) + "," + juce::String(q.k, 3));
        apvts.state.setProperty("rdw_nodes" + juce::String(i + 1), nn.joinIntoString(";"), nullptr);
    }
    juce::StringArray ord;
    for (int i = 0; i < kFxCount; ++i)
        ord.add(juce::String(order_[size_t(i)].load()));
    apvts.state.setProperty("rdw_fxorder", ord.joinIntoString(","), nullptr);
    apvts.state.setProperty("rdw_fxpin", fxPinned_.load(), nullptr);
}

void RiddimWubProcessor::loadExtraFromState()
{
    // Primero se lee todo: asignar modulaciones reescribe esas propiedades del estado
    const auto mods = apvts.state.getProperty("rdw_mod").toString();
    juce::String shapeText[3];
    juce::String nodeText[3];
    for (int i = 0; i < 3; ++i)
    {
        shapeText[i] = apvts.state.getProperty("rdw_lfo" + juce::String(i + 1)).toString();
        nodeText[i] = apvts.state.getProperty("rdw_nodes" + juce::String(i + 1)).toString();
    }
    const auto orderText = apvts.state.getProperty("rdw_fxorder").toString();

    for (auto& d : mod_)
        for (auto& s : d)
        {
            s.src.store(-1);
            s.amount.store(0.0f);
        }
    for (const auto& item : juce::StringArray::fromTokens(mods, ";", ""))
    {
        const auto f = juce::StringArray::fromTokens(item, ",", "");
        if (f.size() != 3)
            continue;
        const int dest = indexOf(f[0]);
        const int src = f[1].getIntValue();
        if (dest < 0)
            continue;
        const int slot = assignMod(dest, src);
        if (slot >= 0)
            mod_[size_t(dest)][size_t(slot)].amount.store(juce::jlimit(-1.0f, 1.0f, f[2].getFloatValue()));
    }

    const int kinds[3] = {6, 6, 6};
    for (int i = 0; i < 3; ++i)
    {
        if (shapeText[i].isEmpty() || !shapeFromString(i, shapeText[i]))
            fillShapePreset(i, kinds[i]);
        else if (nodeText[i].isNotEmpty())
        {
            std::vector<ShapeNode> nn;
            for (const auto& item : juce::StringArray::fromTokens(nodeText[i], ";", ""))
            {
                const auto f = juce::StringArray::fromTokens(item, ",", "");
                if (f.size() == 3)
                    nn.push_back({f[0].getFloatValue(), f[1].getFloatValue(), f[2].getFloatValue()});
            }
            if (nn.size() >= 2)
                setNodes(i, nn);
        }
    }

    // Orden de efectos: los proyectos antiguos guardaban 10; los 3 nuevos se añaden al final
    const auto ord = juce::StringArray::fromTokens(orderText, ",", "");
    std::array<int, kFxCount> o{};
    std::bitset<kFxCount> seen;
    bool ok = ord.size() == 10 || ord.size() == kFxCount;
    for (int i = 0; ok && i < ord.size(); ++i)
    {
        o[size_t(i)] = ord[i].getIntValue();
        if (o[size_t(i)] < 0 || o[size_t(i)] >= ord.size() || seen.test(size_t(o[size_t(i)])))
            ok = false;
        else
            seen.set(size_t(o[size_t(i)]));
    }
    for (int i = 10; ok && i < kFxCount && ord.size() == 10; ++i)
        o[size_t(i)] = i;
    for (int i = 0; i < kFxCount; ++i)
        order_[size_t(i)].store(ok ? o[size_t(i)] : i);
    fxPinned_.store(int(apvts.state.getProperty("rdw_fxpin", 0)) & ((1 << kFxCount) - 1));
    syncExtraToState();
    sendChangeMessage();
}

void RiddimWubProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    syncExtraToState();
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary(*xml, destData);
}

void RiddimWubProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
        if (xml->hasTagName(apvts.state.getType()))
        {
            apvts.replaceState(juce::ValueTree::fromXml(*xml));
            loadExtraFromState();
        }
}

// ---------------------------------------------------------------- presets
void RiddimWubProcessor::setP(const char* id, float plain)
{
    if (auto* p = apvts.getParameter(id))
        p->setValueNotifyingHost(p->convertTo0to1(plain));
}

void RiddimWubProcessor::setMod(const char* destId, int src, float amount)
{
    const int d = indexOf(destId);
    if (d < 0)
        return;
    const int s = assignMod(d, src);
    if (s >= 0)
        setModAmount(d, s, amount);
}

void RiddimWubProcessor::resetToDefaults()
{
    for (int i = 0; i < pid::COUNT; ++i)
        if (auto* p = apvts.getParameter(kDefs[i].id))
            p->setValueNotifyingHost(p->getDefaultValue());
    for (auto& d : mod_)
        for (auto& s : d)
        {
            s.src.store(-1);
            s.amount.store(0.0f);
        }
    const int kinds[3] = {6, 6, 6};
    for (int i = 0; i < 3; ++i)
        fillShapePreset(i, kinds[i]);
    for (int i = 0; i < kFxCount; ++i)
        order_[size_t(i)].store(i);
    fxPinned_.store(0);
    apvts.state.setProperty("rdw_preset", "Init", nullptr);
    syncExtraToState();
    sendChangeMessage();
}

juce::StringArray RiddimWubProcessor::factoryPresetNames() const
{
    return {"Init", "Riddim Wobble", "Growl Formant", "Sub Pressure", "Screech Lead", "Metal Chop", "Fold Wub",
            "Riddim Bounce", "Dist Reese", "Yoi Yoi Vocal", "Talking Bass", "Screamo Growl", "Laser Zap", "Hybrid Lead",
            "Deep Sub Wobble", "Phaser Wub", "Tear Out", "Octave Growl", "Pluck Stab", "Wide Chorus Bass", "Neuro Sweep", "Sub Drop", "FM Growl", "FM Bell Bass",
            "Gun Bass", "Death Pit", "Realm Screech", "Peanut Riddim", "Midnight Growl", "Razorblade", "Venom Formant", "6 Feet Deep",
            "Gun Heavy", "Gun Metal", "Gun Screech", "Gun Vocal", "Gun Digital", "Gun Sub Punch", "Gun Double", "Gun Rattle"};
}

void RiddimWubProcessor::loadFactoryPreset(int index)
{
    resetToDefaults();
    const auto names = factoryPresetNames();
    if (index <= 0 || index >= names.size())
        return;

    switch (index)
    {
    case 1: // wobble clásico: LP con resonancia movido por un LFO 1/8
        setP("oscA_pos", 0.3f);
        setP("oscA_voices", 3);
        setP("oscA_detune", 0.25f);
        setP("sub_level", 0.7f);
        setP("flt1_on", 1);
        setP("flt1_type", 1);
        setP("flt1_cutoff", 500.0f);
        setP("flt1_res", 0.5f);
        setP("flt1_drive", 0.3f);
        setP("lfo1_div", 3);
        setP("fx_dist_on", 1);
        setP("fx_dist_mode", 1);
        setP("fx_dist_drive", 0.35f);
        setP("fx_ott_on", 1);
        setP("fx_ott_depth", 0.4f);
        fillShapePreset(0, 0);
        setMod("flt1_cutoff", 0, 0.55f);
        setMod("oscA_pos", 3, 0.25f);
        break;
    case 2: // gruñido con vocales
        setP("oscA_table", 2);
        setP("oscA_pos", 0.55f);
        setP("oscA_voices", 5);
        setP("oscA_detune", 0.3f);
        setP("oscB_level", 0.5f);
        setP("oscB_pos", 0.7f);
        setP("oscB_oct", -1);
        setP("flt1_on", 1);
        setP("flt1_type", 0);
        setP("flt1_cutoff", 1000.0f);
        setP("flt1_res", 0.6f);
        setP("lfo1_div", 2);
        setP("lfo2_div", 4);
        setP("sub_direct", 1);
        setP("fx_dist_on", 1);
        setP("fx_dist_mode", 0);
        setP("fx_dist_drive", 0.5f);
        setP("fx_ott_on", 1);
        setP("fx_ott_depth", 0.6f);
        fillShapePreset(0, 1);
        fillShapePreset(1, 5);
        setMod("flt1_vowel", 0, 0.85f);
        setMod("oscA_pos", 1, 0.3f);
        break;
    case 3: // sub pesado y limpio
        setP("oscA_level", 0.45f);
        setP("oscA_voices", 1);
        setP("oscA_pos", 0.15f);
        setP("sub_level", 1.0f);
        setP("flt1_on", 1);
        setP("flt1_type", 1);
        setP("flt1_cutoff", 300.0f);
        setP("flt1_res", 0.25f);
        setP("sub_direct", 1);
        setP("menv_decay_ms", 220.0f);
        setP("fx_eq_on", 1);
        setP("fx_eq_low", 3.0f);
        setMod("flt1_cutoff", 3, 0.5f);
        break;
    case 4: // lead agudo con sacudida
        setP("oscA_table", 5);
        setP("oscA_pos", 0.8f);
        setP("oscA_voices", 7);
        setP("oscA_detune", 0.4f);
        setP("oscB_level", 0.6f);
        setP("oscB_pos", 0.9f);
        setP("oscB_oct", 1);
        setP("sub_level", 0.3f);
        setP("flt1_on", 1);
        setP("flt1_type", 2);
        setP("flt1_cutoff", 400.0f);
        setP("flt1_res", 0.4f);
        setP("lfo3_div", 3);
        setP("fx_phaser_on", 1);
        setP("fx_delay_on", 1);
        setP("fx_delay_div", 1);
        setP("fx_delay_mix", 0.2f);
        setP("fx_reverb_on", 1);
        setP("fx_reverb_mix", 0.15f);
        fillShapePreset(2, 3);
        setMod("oscA_pos", 2, 0.3f);
        setMod("flt1_cutoff", 3, 0.4f);
        break;
    case 5: // cortes de cuadrada, para riddim
        setP("oscA_table", 1);
        setP("oscA_pos", 0.4f);
        setP("oscA_voices", 3);
        setP("flt1_on", 1);
        setP("flt1_type", 1);
        setP("flt1_cutoff", 450.0f);
        setP("flt1_res", 0.7f);
        setP("lfo1_div", 3);
        setP("lfo1_smooth", 0.08f);
        setP("fx_dist_on", 1);
        setP("fx_dist_mode", 2);
        setP("fx_dist_drive", 0.45f);
        fillShapePreset(0, 4);
        setMod("flt1_cutoff", 0, 0.7f);
        break;
    case 6: // wub con fold
        setP("oscA_table", 6);
        setP("oscA_pos", 0.2f);
        setP("oscA_voices", 3);
        setP("flt1_on", 1);
        setP("flt1_cutoff", 800.0f);
        setP("flt1_res", 0.4f);
        setP("lfo1_div", 2);
        setP("fx_dist_on", 1);
        setP("fx_dist_mode", 0);
        setP("fx_dist_drive", 0.6f);
        setP("fx_eq_on", 1);
        setP("fx_eq_high", -3.0f);
        fillShapePreset(0, 1);
        setMod("flt1_cutoff", 0, 0.5f);
        setMod("fx_dist_drive", 0, 0.25f);
        break;
    case 7: // riddim de rebote: cuadrada, LFO cuadrado a negras
        setP("oscA_table", 1);
        setP("oscA_pos", 0.7f);
        setP("oscA_voices", 3);
        setP("oscA_detune", 0.15f);
        setP("sub_level", 0.8f);
        setP("flt1_on", 1);
        setP("flt1_type", 1);
        setP("flt1_cutoff", 380.0f);
        setP("flt1_res", 0.55f);
        setP("flt1_drive", 0.25f);
        setP("lfo1_div", 2);
        setP("lfo1_smooth", 0.12f);
        setP("fx_dist_on", 1);
        setP("fx_dist_mode", 2);
        setP("fx_dist_drive", 0.4f);
        setP("fx_ott_on", 1);
        setP("fx_ott_depth", 0.35f);
        fillShapePreset(0, 4);
        setMod("flt1_cutoff", 0, 0.75f);
        break;
    case 8: // reese oscura y lenta
        setP("oscA_pos", 0.2f);
        setP("oscA_voices", 5);
        setP("oscA_detune", 0.45f);
        setP("oscB_level", 0.7f);
        setP("oscB_pos", 0.2f);
        setP("oscB_voices", 5);
        setP("oscB_detune", 0.5f);
        setP("oscB_fine", 12.0f);
        setP("sub_level", 0.6f);
        setP("flt1_on", 1);
        setP("flt1_type", 1);
        setP("flt1_cutoff", 700.0f);
        setP("flt1_res", 0.3f);
        setP("lfo1_div", 1);
        setP("fx_dist_on", 1);
        setP("fx_dist_drive", 0.3f);
        setP("fx_chorus_on", 1);
        setP("fx_chorus_mix", 0.3f);
        fillShapePreset(0, 1);
        setMod("flt1_cutoff", 0, 0.4f);
        break;
    case 9: // yoi yoi: vocales que se abren y cierran
        setP("oscA_table", 2);
        setP("oscA_pos", 0.5f);
        setP("oscA_voices", 3);
        setP("sub_level", 0.5f);
        setP("flt1_on", 1);
        setP("flt1_type", 0);
        setP("flt1_cutoff", 900.0f);
        setP("flt1_res", 0.65f);
        setP("lfo1_div", 3);
        setP("sub_direct", 1);
        setP("fx_dist_on", 1);
        setP("fx_dist_mode", 1);
        setP("fx_dist_drive", 0.4f);
        setP("fx_ott_on", 1);
        setP("fx_ott_depth", 0.5f);
        fillShapePreset(0, 1);
        setMod("flt1_vowel", 0, 0.9f);
        break;
    case 10: // bajo que habla: la vocal sube con una sierra
        setP("oscA_table", 2);
        setP("oscA_pos", 0.3f);
        setP("oscA_voices", 4);
        setP("oscA_detune", 0.2f);
        setP("oscB_level", 0.4f);
        setP("oscB_oct", -1);
        setP("flt1_on", 1);
        setP("flt1_type", 0);
        setP("flt1_cutoff", 1200.0f);
        setP("flt1_res", 0.55f);
        setP("lfo1_div", 2);
        setP("sub_direct", 1);
        setP("fx_dist_on", 1);
        setP("fx_dist_mode", 0);
        setP("fx_dist_drive", 0.35f);
        setP("fx_ott_on", 1);
        setP("fx_ott_depth", 0.6f);
        fillShapePreset(0, 3);
        setMod("flt1_vowel", 0, 0.8f);
        setMod("oscA_pos", 3, 0.3f);
        break;
    case 11: // grito: cresta aguda barrida por la envolvente
        setP("oscA_table", 5);
        setP("oscA_pos", 0.2f);
        setP("oscA_voices", 5);
        setP("oscA_detune", 0.35f);
        setP("sub_level", 0.5f);
        setP("flt1_on", 1);
        setP("flt1_type", 4);
        setP("flt1_cutoff", 300.0f);
        setP("flt1_res", 0.45f);
        setP("flt1_mix", 0.6f);
        setP("menv_decay_ms", 260.0f);
        setP("menv_sustain", 0.2f);
        setP("lfo1_div", 3);
        setP("fx_dist_on", 1);
        setP("fx_dist_mode", 2);
        setP("fx_dist_drive", 0.5f);
        setP("fx_ott_on", 1);
        setP("fx_ott_depth", 0.7f);
        setP("fx_ott_up", 0.8f);
        fillShapePreset(0, 1);
        setMod("oscA_pos", 3, 0.7f);
        setMod("flt1_cutoff", 0, 0.5f);
        break;
    case 12: // zap de láser: sync que cae con la envolvente
        setP("oscA_table", 7);
        setP("oscA_pos", 0.9f);
        setP("oscA_voices", 1);
        setP("oscA_warp2", 0.55f);
        setP("sub_level", 0.0f);
        setP("amp_decay_ms", 260.0f);
        setP("amp_sustain", 0.0f);
        setP("menv_decay_ms", 220.0f);
        setP("menv_sustain", 0.0f);
        setP("flt1_on", 1);
        setP("flt1_type", 2);
        setP("flt1_cutoff", 200.0f);
        setP("fx_delay_on", 1);
        setP("fx_delay_div", 2);
        setP("fx_delay_fb", 0.45f);
        setP("fx_delay_mix", 0.3f);
        setP("fx_delay_ping", 1);
        setP("fx_reverb_on", 1);
        setP("fx_reverb_mix", 0.2f);
        setMod("oscA_warp2", 3, 0.45f);
        break;
    case 13: // lead híbrido ancho
        setP("oscA_table", 4);
        setP("oscA_pos", 0.35f);
        setP("oscA_voices", 7);
        setP("oscA_detune", 0.4f);
        setP("oscB_level", 0.5f);
        setP("oscB_table", 0);
        setP("oscB_pos", 0.5f);
        setP("oscB_oct", 1);
        setP("sub_level", 0.4f);
        setP("flt1_on", 1);
        setP("flt1_type", 1);
        setP("flt1_cutoff", 3500.0f);
        setP("flt1_res", 0.25f);
        setP("amp_attack_ms", 4.0f);
        setP("amp_release_ms", 260.0f);
        setP("fx_chorus_on", 1);
        setP("fx_chorus_mix", 0.4f);
        setP("fx_delay_on", 1);
        setP("fx_delay_mix", 0.2f);
        setP("fx_reverb_on", 1);
        setP("fx_reverb_size", 0.6f);
        setP("fx_reverb_mix", 0.22f);
        setP("lfo1_div", 4);
        fillShapePreset(0, 0);
        setMod("oscA_pos", 0, 0.3f);
        break;
    case 14: // sub profundo con wobble lento
        setP("oscA_level", 0.35f);
        setP("oscA_voices", 1);
        setP("oscA_pos", 0.05f);
        setP("sub_level", 1.0f);
        setP("flt1_on", 1);
        setP("flt1_type", 1);
        setP("flt1_cutoff", 220.0f);
        setP("flt1_res", 0.2f);
        setP("sub_direct", 1);
        setP("lfo1_div", 2);
        setP("fx_dist_on", 1);
        setP("fx_dist_mode", 1);
        setP("fx_dist_drive", 0.2f);
        setP("fx_eq_on", 1);
        setP("fx_eq_low", 2.5f);
        fillShapePreset(0, 0);
        setMod("flt1_cutoff", 0, 0.5f);
        break;
    case 15: // wub con phaser
        setP("oscA_pos", 0.4f);
        setP("oscA_voices", 3);
        setP("oscA_detune", 0.3f);
        setP("sub_level", 0.6f);
        setP("flt1_on", 1);
        setP("flt1_type", 1);
        setP("flt1_cutoff", 650.0f);
        setP("flt1_res", 0.45f);
        setP("lfo1_div", 3);
        setP("fx_phaser_on", 1);
        setP("fx_phaser_depth", 0.8f);
        setP("fx_phaser_fb", 0.5f);
        setP("fx_phaser_mix", 0.5f);
        setP("fx_ott_on", 1);
        setP("fx_ott_depth", 0.4f);
        fillShapePreset(0, 1);
        setMod("flt1_cutoff", 0, 0.6f);
        break;
    case 16: // desgarro metálico con LFO aleatorio
        setP("oscA_table", 3);
        setP("oscA_pos", 0.5f);
        setP("oscA_voices", 3);
        setP("oscA_detune", 0.3f);
        setP("sub_level", 0.4f);
        setP("flt1_on", 1);
        setP("flt1_type", 3);
        setP("flt1_cutoff", 900.0f);
        setP("flt1_res", 0.55f);
        setP("lfo1_div", 4);
        setP("lfo2_div", 2);
        setP("fx_dist_on", 1);
        setP("fx_dist_mode", 2);
        setP("fx_dist_drive", 0.6f);
        setP("fx_ott_on", 1);
        setP("fx_ott_depth", 0.65f);
        fillShapePreset(0, 5);
        fillShapePreset(1, 4);
        setMod("flt1_cutoff", 0, 0.5f);
        setMod("oscA_pos", 1, 0.35f);
        break;
    case 17: // dos filtros en paralelo: LP grave + BP agudo
        setP("oscA_pos", 0.3f);
        setP("oscA_voices", 3);
        setP("oscB_table", 2);
        setP("oscB_level", 0.5f);
        setP("oscB_pos", 0.4f);
        setP("oscB_oct", -1);
        setP("flt_parallel", 1);
        setP("flt1_on", 1);
        setP("flt1_type", 1);
        setP("flt1_cutoff", 450.0f);
        setP("flt1_res", 0.5f);
        setP("flt2_on", 1);
        setP("flt2_type", 3);
        setP("flt2_cutoff", 1800.0f);
        setP("flt2_res", 0.5f);
        setP("lfo1_div", 3);
        setP("lfo2_div", 2);
        setP("fx_dist_on", 1);
        setP("fx_dist_drive", 0.35f);
        fillShapePreset(0, 1);
        fillShapePreset(1, 3);
        setMod("flt1_cutoff", 0, 0.6f);
        setMod("flt2_cutoff", 1, 0.5f);
        break;
    case 18: // stab corto
        setP("oscA_pos", 0.6f);
        setP("oscA_voices", 5);
        setP("oscA_detune", 0.3f);
        setP("sub_level", 0.4f);
        setP("amp_decay_ms", 180.0f);
        setP("amp_sustain", 0.0f);
        setP("amp_release_ms", 120.0f);
        setP("menv_decay_ms", 200.0f);
        setP("menv_sustain", 0.0f);
        setP("flt1_on", 1);
        setP("flt1_type", 1);
        setP("flt1_cutoff", 300.0f);
        setP("flt1_res", 0.4f);
        setP("fx_dist_on", 1);
        setP("fx_dist_drive", 0.3f);
        setP("fx_reverb_on", 1);
        setP("fx_reverb_mix", 0.25f);
        setMod("flt1_cutoff", 3, 0.75f);
        break;
    case 19: // bajo ancho con chorus y flanger
        setP("oscA_voices", 7);
        setP("oscA_detune", 0.5f);
        setP("oscA_pos", 0.35f);
        setP("oscB_level", 0.5f);
        setP("oscB_voices", 5);
        setP("oscB_detune", 0.4f);
        setP("sub_level", 0.7f);
        setP("flt1_on", 1);
        setP("flt1_type", 1);
        setP("flt1_cutoff", 900.0f);
        setP("flt1_res", 0.25f);
        setP("lfo1_div", 1);
        setP("fx_chorus_on", 1);
        setP("fx_chorus_mix", 0.45f);
        setP("fx_flanger_on", 1);
        setP("fx_flanger_mix", 0.3f);
        setP("fx_eq_on", 1);
        setP("fx_eq_low", 2.0f);
        fillShapePreset(0, 1);
        setMod("flt1_cutoff", 0, 0.35f);
        break;
    case 20: // neuro: dos LFO distintos y filtros en serie
        setP("oscA_pos", 0.25f);
        setP("oscA_voices", 3);
        setP("oscA_detune", 0.35f);
        setP("oscB_table", 3);
        setP("oscB_level", 0.4f);
        setP("oscB_pos", 0.6f);
        setP("sub_level", 0.5f);
        setP("flt1_on", 1);
        setP("flt1_type", 1);
        setP("flt1_cutoff", 600.0f);
        setP("flt1_res", 0.5f);
        setP("flt2_on", 1);
        setP("flt2_type", 4);
        setP("flt2_cutoff", 260.0f);
        setP("flt2_res", 0.45f);
        setP("flt2_mix", 0.5f);
        setP("lfo1_div", 3);
        setP("lfo2_div", 5);
        setP("fx_dist_on", 1);
        setP("fx_dist_mode", 0);
        setP("fx_dist_drive", 0.45f);
        setP("fx_ott_on", 1);
        setP("fx_ott_depth", 0.75f);
        setP("fx_ott_up", 0.8f);
        fillShapePreset(0, 1);
        fillShapePreset(1, 0);
        setMod("flt1_cutoff", 0, 0.6f);
        setMod("oscB_pos", 1, 0.4f);
        setMod("flt2_cutoff", 1, 0.35f);
        break;
    case 22: // FM: B (seno, en silencio) modula a A; el LFO abre y cierra el indice
        setP("oscA_table", 7);
        setP("oscA_pos", 0.0f);
        setP("oscA_voices", 2);
        setP("oscA_detune", 0.1f);
        setP("oscB_table", 7);
        setP("oscB_pos", 0.0f);
        setP("oscB_level", 0.0f);
        setP("oscB_oct", 0);
        setP("oscA_fm", 0.3f);
        setP("sub_level", 0.6f);
        setP("flt1_on", 1);
        setP("flt1_type", 1);
        setP("flt1_cutoff", 2500.0f);
        setP("flt1_res", 0.25f);
        setP("lfo1_div", 3);
        setP("fx_dist_on", 1);
        setP("fx_dist_drive", 0.3f);
        setP("fx_ott_on", 1);
        setP("fx_ott_depth", 0.4f);
        fillShapePreset(0, 0);
        setMod("oscA_fm", 0, 0.5f);
        setMod("flt1_cutoff", 0, 0.3f);
        break;
    case 23: // FM de campana: razon 3:1 (B una octava y una quinta arriba) con caida de la envolvente
        setP("oscA_table", 7);
        setP("oscA_pos", 0.0f);
        setP("oscA_voices", 1);
        setP("oscB_table", 7);
        setP("oscB_pos", 0.0f);
        setP("oscB_level", 0.0f);
        setP("oscB_oct", 1);
        setP("oscB_semi", 7);
        setP("oscA_fm", 0.15f);
        setP("sub_level", 0.7f);
        setP("flt1_on", 1);
        setP("flt1_type", 1);
        setP("flt1_cutoff", 6000.0f);
        setP("amp_decay_ms", 350.0f);
        setP("amp_sustain", 0.5f);
        setP("fx_reverb_on", 1);
        setP("fx_reverb_mix", 0.12f);
        setMod("oscA_fm", 3, 0.5f);
        break;
    // ---- tearout (referencias: MARAUDA y Nimda, a partir de descripciones de su sonido)
    case 24: // machine gun (referencia: loop de machine gun bass): sub dominante cuyo tono salta ~5 st a ~22 Hz, rafaga brillante que cae, muy comprimido
        setP("oscA_table", 27);
        setP("oscA_pos", 0.35f);
        setP("oscA_voices", 2);
        setP("oscA_detune", 0.15f);
        setP("oscA_level", 0.05f);
        setP("oscA_fm", 0.3f);
        setP("oscB_table", 7);
        setP("oscB_level", 0.0f);
        setP("sub_level", 1.0f);
        setP("sub_octave", 0);
        setP("sub_dry", 0);
        setP("amp_attack_ms", 0.0f);
        setP("amp_decay_ms", 1500.0f);
        setP("amp_sustain", 1.0f);
        setP("amp_release_ms", 25.0f);
        setP("menv_decay_ms", 350.0f);
        setP("menv_sustain", 0.0f);
        setP("flt1_on", 1);
        setP("flt1_type", 1);
        setP("flt1_cutoff", 160.0f);
        setP("flt1_res", 0.2f);
        setP("lfo1_div", 5);
        fillShapePreset(0, 4);
        setP("shot_level", 1.0f);
        setP("shot_drop", 2.0f);
        setP("shot_time", 25.0f);
        setP("shot_body", 90.0f);
        setP("shot_click", 1.0f);
        setP("shot_clicktime", 100.0f);
        setP("shot_hard", 0.7f);
        setP("fx_dist_on", 0);
        setP("fx_dist_mode", 2);
        setP("fx_dist_drive", 0.85f);
        setP("fx_clip_on", 1);
        setP("fx_clip_type", 0);
        setP("fx_clip_drive", 0.5f);
        setP("fx_clip_ceil", -0.5f);
        setP("fx_ott_on", 1);
        setP("fx_ott_depth", 0.5f);
        setP("fx_flt_on", 1); // filtro FX DESPUES del clipper: el recorte genera armonicos y este los cierra con la envolvente
        setP("fx_flt_type", 1);
        setP("fx_flt_cutoff", 3600.0f);
        setP("fx_flt_res", 0.1f);
        {
            const int o[RiddimWubProcessor::kFxCount] = {0, 1, 2, 4, 5, 6, 7, 8, 9, 10, 11, 12, 3};
            for (int i = 0; i < kFxCount; ++i)
                order_[size_t(i)].store(o[i]);
        }
        setMod("fx_flt_cutoff", 3, 0.6f);
        setMod("sub_pitch", 0, 0.052f);   // LFO cuadrado rapido: el "rat-tat" del machine gun
        setMod("oscA_pitch", 0, 0.052f);
        setMod("flt1_cutoff", 3, 0.45f);  // la envolvente abre el filtro al inicio y lo cierra
        break;
    case 25: // deathstep: metal oscuro con LFO aleatorio rapido, dos filtros, shift y phaser
        setP("oscA_table", 3);
        setP("oscA_pos", 0.55f);
        setP("oscA_voices", 4);
        setP("oscA_detune", 0.4f);
        setP("oscA_stereo", 0.7f);
        setP("oscB_table", 21);
        setP("oscB_level", 0.35f);
        setP("oscB_oct", -1);
        setP("oscB_warp1", 0.3f);
        setP("oscA_fm", 0.15f);
        setP("sub_level", 0.6f);
        setP("sub_dry", 1);
        setP("flt1_on", 1);
        setP("flt1_type", 3);
        setP("flt1_cutoff", 700.0f);
        setP("flt1_res", 0.6f);
        setP("flt2_on", 1);
        setP("flt2_type", 2);
        setP("flt2_cutoff", 160.0f);
        setP("flt2_res", 0.2f);
        setP("lfo1_div", 4);
        setP("lfo2_div", 3);
        setP("fx_dist_on", 1);
        setP("fx_dist_mode", 0);
        setP("fx_dist_drive", 0.7f);
        setP("fx_shift_on", 1);
        setP("fx_shift_hz", -18.0f);
        setP("fx_shift_mix", 0.2f);
        setP("fx_phaser_on", 1);
        setP("fx_phaser_depth", 0.6f);
        setP("fx_phaser_fb", 0.5f);
        setP("fx_phaser_mix", 0.3f);
        setP("fx_ott_on", 1);
        setP("fx_ott_depth", 0.6f);
        fillShapePreset(0, 5);
        fillShapePreset(1, 4);
        setMod("flt1_cutoff", 0, 0.5f);
        setMod("oscA_pos", 1, 0.3f);
        setMod("oscB_warp1", 0, 0.35f);
        setMod("oscA_fm", 5, 0.4f);
        setMod("oscA_pitch", 0, 0.05f); // LFO aleatorio mueve el tono unos 2 semitonos: inestable, sucio
        setP("noise_type", 5); // digital: aspereza de bits
        setP("noise_level", 0.12f);
        setP("noise_tone", 0.8f);
        setP("fx_mb_on", 1);
        setP("fx_mb_mode", 0);
        setP("fx_mb_low", 0.05f);
        setP("fx_mb_mid", 0.6f);
        setP("fx_mb_high", 0.4f);
        setP("fx_crush_on", 1);
        setP("fx_crush_bits", 6.0f);
        setP("fx_crush_rate", 0.15f);
        setP("fx_crush_mix", 0.35f);
        break;
    case 26: // screech: tabla chirriante, paso de banda que sube y baja, flanger y delay corto
        setP("oscA_table", 5);
        setP("oscA_pos", 0.5f);
        setP("oscA_voices", 5);
        setP("oscA_detune", 0.35f);
        setP("oscB_table", 24);
        setP("oscB_level", 0.3f);
        setP("oscB_oct", 1);
        setP("sub_level", 0.5f);
        setP("sub_dry", 1);
        setP("flt1_on", 1);
        setP("flt1_type", 3);
        setP("flt1_cutoff", 1800.0f);
        setP("flt1_res", 0.55f);
        setP("flt1_drive", 0.25f);
        setP("lfo1_div", 3);
        setP("lfo2_div", 4);
        setP("fx_dist_on", 1);
        setP("fx_dist_mode", 2);
        setP("fx_dist_drive", 0.55f);
        setP("fx_flanger_on", 1);
        setP("fx_flanger_depth", 0.5f);
        setP("fx_flanger_fb", 0.55f);
        setP("fx_flanger_mix", 0.3f);
        setP("fx_delay_on", 1);
        setP("fx_delay_div", 1);
        setP("fx_delay_fb", 0.25f);
        setP("fx_delay_mix", 0.12f);
        setP("fx_eq_on", 1);
        setP("fx_eq_high", 2.0f);
        setP("fx_ott_on", 1);
        setP("fx_ott_depth", 0.5f);
        fillShapePreset(0, 1);
        fillShapePreset(1, 5);
        setMod("flt1_cutoff", 0, 0.55f);
        setMod("oscA_pos", 0, 0.25f);
        setMod("oscB_pos", 1, 0.3f);
        setMod("flt1_res", 5, 0.25f);
        setMod("oscA_pitch", 1, 0.04f);
        setP("noise_type", 3); // azul: aire en los agudos del screech
        setP("noise_level", 0.1f);
        setP("noise_tone", 0.9f);
        setP("fx_clip_on", 1);
        setP("fx_clip_type", 1);
        setP("fx_clip_drive", 0.3f);
        setP("fx_clip_ceil", -1.5f);
        break;
    case 27: // riddim: patron repetido; gate cuadrado a 1/8, segundo LFO en la forma de onda, Sub con RBass
        setP("oscA_table", 19);
        setP("oscA_pos", 0.4f);
        setP("oscA_voices", 3);
        setP("oscA_detune", 0.2f);
        setP("oscB_table", 2);
        setP("oscB_level", 0.4f);
        setP("oscB_oct", -1);
        setP("sub_level", 0.7f);
        setP("sub_dry", 1);
        setP("sub_rb_on", 1);
        setP("sub_rb_freq", 90.0f);
        setP("sub_rb_int", 2.0f);
        setP("flt1_on", 1);
        setP("flt1_type", 1);
        setP("flt1_cutoff", 650.0f);
        setP("flt1_res", 0.5f);
        setP("flt1_drive", 0.35f);
        setP("lfo1_div", 3);
        setP("lfo2_div", 2);
        setP("fx_dist_on", 1);
        setP("fx_dist_mode", 1);
        setP("fx_dist_drive", 0.5f);
        setP("fx_chorus_on", 1);
        setP("fx_chorus_depth", 0.4f);
        setP("fx_chorus_mix", 0.2f);
        setP("fx_eq_on", 1);
        setP("fx_eq_low", 1.5f);
        setP("fx_ott_on", 1);
        setP("fx_ott_depth", 0.5f);
        fillShapePreset(0, 4);
        fillShapePreset(1, 6);
        setMod("flt1_cutoff", 0, 0.6f);
        setMod("oscB_pos", 1, 0.4f);
        setMod("flt1_res", 4, 0.15f);
        setMod("fx_dist_drive", 5, 0.3f);
        setP("noise_type", 1);
        setP("noise_level", 0.08f);
        setP("noise_tone", 0.5f);
        setP("fx_mb_on", 1);
        setP("fx_mb_mode", 1);
        setP("fx_mb_low", 0.1f);
        setP("fx_mb_mid", 0.3f);
        setP("fx_mb_high", 0.15f);
        break;
    case 28: // growl con FM: el indice se mueve con un LFO triangular, vocal movida por LFO 2, reverb corto
        setP("oscA_table", 13);
        setP("oscA_pos", 0.45f);
        setP("oscA_voices", 3);
        setP("oscA_detune", 0.25f);
        setP("oscB_table", 7);
        setP("oscB_pos", 0.0f);
        setP("oscB_level", 0.0f);
        setP("oscB_semi", 7);
        setP("oscA_fm", 0.35f);
        setP("sub_level", 0.6f);
        setP("sub_dry", 1);
        setP("flt1_on", 1);
        setP("flt1_type", 0);
        setP("flt1_cutoff", 1200.0f);
        setP("flt1_res", 0.4f);
        setP("lfo1_div", 3);
        setP("lfo2_div", 4);
        setP("fx_dist_on", 1);
        setP("fx_dist_mode", 0);
        setP("fx_dist_drive", 0.5f);
        setP("fx_phaser_on", 1);
        setP("fx_phaser_mix", 0.25f);
        setP("fx_reverb_on", 1);
        setP("fx_reverb_mix", 0.1f);
        setP("fx_reverb_decay", 0.3f);
        setP("fx_ott_on", 1);
        setP("fx_ott_depth", 0.55f);
        fillShapePreset(0, 1);
        fillShapePreset(1, 5);
        setMod("oscA_fm", 0, 0.45f);
        setMod("flt1_vowel", 1, 0.4f);
        setMod("oscB_fm", 6, 0.3f);
        setP("noise_type", 7); // viento
        setP("noise_level", 0.1f);
        setP("noise_tone", 0.6f);
        break;
    case 29: // cuchilla: sincronia dura brillante, filtro peine, shift y flanger
        setP("oscA_table", 16);
        setP("oscA_pos", 0.5f);
        setP("oscA_voices", 3);
        setP("oscA_detune", 0.3f);
        setP("oscB_table", 17);
        setP("oscB_level", 0.3f);
        setP("oscB_semi", 12);
        setP("sub_level", 0.5f);
        setP("sub_dry", 1);
        setP("flt1_on", 1);
        setP("flt1_type", 4);
        setP("flt1_cutoff", 1500.0f);
        setP("flt1_res", 0.45f);
        setP("lfo1_div", 4);
        setP("lfo2_div", 5);
        setP("fx_dist_on", 1);
        setP("fx_dist_mode", 2);
        setP("fx_dist_drive", 0.6f);
        setP("fx_shift_on", 1);
        setP("fx_shift_hz", 35.0f);
        setP("fx_shift_mix", 0.25f);
        setP("fx_flanger_on", 1);
        setP("fx_flanger_mix", 0.25f);
        setP("fx_eq_on", 1);
        setP("fx_eq_high", 3.0f);
        setP("fx_ott_on", 1);
        setP("fx_ott_depth", 0.5f);
        fillShapePreset(0, 3);
        fillShapePreset(1, 4);
        setMod("flt1_cutoff", 0, 0.5f);
        setMod("oscA_warp1", 0, 0.3f);
        setMod("oscB_pos", 1, 0.25f);
        setMod("fx_shift_hz", 5, 0.3f);
        setMod("oscA_pitch", 0, 0.1f); // sierra que cae: sirena de unos 5 semitonos
        setP("noise_type", 6); // metalico
        setP("noise_level", 0.1f);
        setP("noise_tone", 0.85f);
        setP("fx_crush_on", 1);
        setP("fx_crush_bits", 8.0f);
        setP("fx_crush_rate", 0.3f);
        setP("fx_crush_mix", 0.3f);
        setP("fx_clip_on", 1);
        setP("fx_clip_type", 0);
        setP("fx_clip_drive", 0.2f);
        setP("fx_clip_ceil", -2.0f);
        break;
    case 30: // vocal: filtro de formantes con la vocal moviendose, chorus y delay
        setP("oscA_table", 2);
        setP("oscA_pos", 0.3f);
        setP("oscA_voices", 3);
        setP("oscA_detune", 0.2f);
        setP("oscB_table", 12);
        setP("oscB_level", 0.3f);
        setP("oscB_oct", -1);
        setP("sub_level", 0.6f);
        setP("sub_dry", 1);
        setP("flt1_on", 1);
        setP("flt1_type", 0);
        setP("flt1_cutoff", 1800.0f);
        setP("flt1_res", 0.5f);
        setP("flt1_vowel", 0.2f);
        setP("lfo1_div", 2);
        setP("lfo2_div", 3);
        setP("fx_dist_on", 1);
        setP("fx_dist_mode", 1);
        setP("fx_dist_drive", 0.5f);
        setP("fx_chorus_on", 1);
        setP("fx_chorus_mix", 0.25f);
        setP("fx_delay_on", 1);
        setP("fx_delay_div", 3);
        setP("fx_delay_fb", 0.3f);
        setP("fx_delay_mix", 0.1f);
        setP("fx_ott_on", 1);
        setP("fx_ott_depth", 0.5f);
        fillShapePreset(0, 3);
        fillShapePreset(1, 1);
        setMod("flt1_vowel", 0, 0.7f);
        setMod("oscA_pos", 1, 0.3f);
        setMod("flt1_cutoff", 5, 0.3f);
        setP("noise_type", 4); // crujido de vinilo
        setP("noise_level", 0.12f);
        setP("noise_tone", 0.7f);
        break;
    case 31: // medio profundo: dominado por el Sub con RBass, poca distorsion, EQ y reverb en la cola
        setP("oscA_table", 0);
        setP("oscA_pos", 0.25f);
        setP("oscA_voices", 2);
        setP("oscA_detune", 0.15f);
        setP("oscA_level", 0.55f);
        setP("sub_level", 0.9f);
        setP("sub_rb_on", 1);
        setP("sub_rb_freq", 70.0f);
        setP("sub_rb_int", 4.0f);
        setP("flt1_on", 1);
        setP("flt1_type", 1);
        setP("flt1_cutoff", 420.0f);
        setP("flt1_res", 0.35f);
        setP("lfo1_div", 2);
        setP("fx_dist_on", 1);
        setP("fx_dist_mode", 1);
        setP("fx_dist_drive", 0.3f);
        setP("fx_eq_on", 1);
        setP("fx_eq_low", 2.0f);
        setP("fx_eq_high", -3.0f);
        setP("fx_reverb_on", 1);
        setP("fx_reverb_mix", 0.08f);
        setP("fx_reverb_decay", 0.35f);
        fillShapePreset(0, 0);
        setMod("flt1_cutoff", 0, 0.5f);
        setMod("oscA_pos", 3, 0.2f);
        setMod("flt1_res", 4, 0.2f);
        setP("noise_type", 2); // marron: grave suave de relleno
        setP("noise_level", 0.1f);
        setP("noise_tone", 0.3f);
        break;
    // ---- variantes de gun bass: ataque instantaneo, caida de tono y de FM con la envolvente
    case 32: // Gun Heavy: mas grave y pesado, caida larga
        setP("oscA_table", 27);
        setP("oscA_pos", 0.35f);
        setP("oscA_voices", 2);
        setP("oscA_detune", 0.15f);
        setP("oscA_level", 0.05f);
        setP("oscA_fm", 0.3f);
        setP("oscB_level", 0.0f);
        setP("sub_level", 1.0f);
        setP("sub_octave", -1);
        setP("sub_dry", 0);
        setP("noise_type", 0);
        setP("amp_attack_ms", 0.0f);
        setP("amp_decay_ms", 1500.0f);
        setP("amp_sustain", 1.0f);
        setP("amp_release_ms", 25.0f);
        setP("menv_decay_ms", 450.0f);
        setP("menv_sustain", 0.0f);
        setP("flt1_on", 1);
        setP("flt1_type", 1);
        setP("flt1_cutoff", 130.0f);
        setP("flt1_res", 0.2f);
        setP("lfo1_div", 5);
        fillShapePreset(0, 4);
        setP("shot_level", 1.0f);
        setP("shot_drop", 2.5f);
        setP("shot_time", 40.0f);
        setP("shot_body", 160.0f);
        setP("shot_click", 1.0f);
        setP("shot_clicktime", 100.0f);
        setP("shot_hard", 0.7f);
        setP("fx_clip_on", 1);
        setP("fx_clip_type", 0);
        setP("fx_clip_drive", 0.6f);
        setP("fx_clip_ceil", -0.5f);
        setP("fx_ott_on", 1);
        setP("fx_ott_depth", 0.5f);
        setP("fx_flt_on", 1);
        setP("fx_flt_type", 1);
        setP("fx_flt_cutoff", 3600.0f);
        setP("fx_flt_res", 0.1f);
        {
            const int o[RiddimWubProcessor::kFxCount] = {0, 1, 2, 4, 5, 6, 7, 8, 9, 10, 11, 12, 3};
            for (int i = 0; i < kFxCount; ++i)
                order_[size_t(i)].store(o[i]);
        }
        setMod("fx_flt_cutoff", 3, 0.6f);
        setMod("sub_pitch", 0, 0.045f);
        setMod("oscA_pitch", 0, 0.045f);
        setMod("flt1_cutoff", 3, 0.45f);
        break;
    case 33: // Gun Metal: tabla metalica, FM alta, ruido metalico
        setP("oscA_table", 11);
        setP("oscA_pos", 0.5f);
        setP("oscA_voices", 2);
        setP("oscA_detune", 0.15f);
        setP("oscA_level", 0.18f);
        setP("oscA_fm", 0.6f);
        setP("oscB_level", 0.0f);
        setP("sub_level", 1.0f);
        setP("sub_octave", 0);
        setP("sub_dry", 0);
        setP("noise_type", 6);
        setP("amp_attack_ms", 0.0f);
        setP("amp_decay_ms", 1500.0f);
        setP("amp_sustain", 1.0f);
        setP("amp_release_ms", 25.0f);
        setP("menv_decay_ms", 350.0f);
        setP("menv_sustain", 0.0f);
        setP("flt1_on", 1);
        setP("flt1_type", 1);
        setP("flt1_cutoff", 160.0f);
        setP("flt1_res", 0.2f);
        setP("lfo1_div", 5);
        fillShapePreset(0, 4);
        setP("shot_level", 1.0f);
        setP("shot_drop", 2.0f);
        setP("shot_time", 25.0f);
        setP("shot_body", 90.0f);
        setP("shot_click", 1.0f);
        setP("shot_clicktime", 100.0f);
        setP("shot_hard", 0.9f);
        setP("fx_clip_on", 1);
        setP("fx_clip_type", 0);
        setP("fx_clip_drive", 0.55f);
        setP("fx_clip_ceil", -0.5f);
        setP("fx_ott_on", 1);
        setP("fx_ott_depth", 0.5f);
        setP("fx_flt_on", 1);
        setP("fx_flt_type", 1);
        setP("fx_flt_cutoff", 5000.0f);
        setP("fx_flt_res", 0.1f);
        {
            const int o[RiddimWubProcessor::kFxCount] = {0, 1, 2, 4, 5, 6, 7, 8, 9, 10, 11, 12, 3};
            for (int i = 0; i < kFxCount; ++i)
                order_[size_t(i)].store(o[i]);
        }
        setMod("fx_flt_cutoff", 3, 0.6f);
        setMod("sub_pitch", 0, 0.06f);
        setMod("oscA_pitch", 0, 0.06f);
        setMod("flt1_cutoff", 3, 0.45f);
        break;
    case 34: // Gun Screech: chirrido agudo en el disparo, pasa de brillante a oscuro
        setP("oscA_table", 26);
        setP("oscA_pos", 0.35f);
        setP("oscA_voices", 2);
        setP("oscA_detune", 0.15f);
        setP("oscA_level", 0.12f);
        setP("oscA_fm", 0.3f);
        setP("oscB_level", 0.0f);
        setP("sub_level", 1.0f);
        setP("sub_octave", 0);
        setP("sub_dry", 0);
        setP("noise_type", 3);
        setP("amp_attack_ms", 0.0f);
        setP("amp_decay_ms", 1500.0f);
        setP("amp_sustain", 1.0f);
        setP("amp_release_ms", 25.0f);
        setP("menv_decay_ms", 350.0f);
        setP("menv_sustain", 0.0f);
        setP("flt1_on", 1);
        setP("flt1_type", 1);
        setP("flt1_cutoff", 160.0f);
        setP("flt1_res", 0.2f);
        setP("lfo1_div", 5);
        fillShapePreset(0, 4);
        setP("shot_level", 1.0f);
        setP("shot_drop", 3.0f);
        setP("shot_time", 15.0f);
        setP("shot_body", 90.0f);
        setP("shot_click", 1.0f);
        setP("shot_clicktime", 140.0f);
        setP("shot_hard", 0.7f);
        setP("fx_clip_on", 1);
        setP("fx_clip_type", 0);
        setP("fx_clip_drive", 0.45f);
        setP("fx_clip_ceil", -0.5f);
        setP("fx_ott_on", 1);
        setP("fx_ott_depth", 0.5f);
        setP("fx_flt_on", 1);
        setP("fx_flt_type", 1);
        setP("fx_flt_cutoff", 7000.0f);
        setP("fx_flt_res", 0.1f);
        {
            const int o[RiddimWubProcessor::kFxCount] = {0, 1, 2, 4, 5, 6, 7, 8, 9, 10, 11, 12, 3};
            for (int i = 0; i < kFxCount; ++i)
                order_[size_t(i)].store(o[i]);
        }
        setMod("fx_flt_cutoff", 3, 0.75f);
        setMod("sub_pitch", 0, 0.07f);
        setMod("oscA_pitch", 0, 0.07f);
        setMod("flt1_cutoff", 3, 0.45f);
        break;
    case 35: // Gun Vocal: filtro pasa-banda tipo vocal tras el clipper
        setP("oscA_table", 27);
        setP("oscA_pos", 0.35f);
        setP("oscA_voices", 2);
        setP("oscA_detune", 0.15f);
        setP("oscA_level", 0.15f);
        setP("oscA_fm", 0.3f);
        setP("oscB_level", 0.0f);
        setP("sub_level", 1.0f);
        setP("sub_octave", 0);
        setP("sub_dry", 0);
        setP("noise_type", 0);
        setP("amp_attack_ms", 0.0f);
        setP("amp_decay_ms", 1500.0f);
        setP("amp_sustain", 1.0f);
        setP("amp_release_ms", 25.0f);
        setP("menv_decay_ms", 350.0f);
        setP("menv_sustain", 0.0f);
        setP("flt1_on", 1);
        setP("flt1_type", 1);
        setP("flt1_cutoff", 160.0f);
        setP("flt1_res", 0.2f);
        setP("lfo1_div", 5);
        fillShapePreset(0, 4);
        setP("shot_level", 1.0f);
        setP("shot_drop", 2.0f);
        setP("shot_time", 25.0f);
        setP("shot_body", 90.0f);
        setP("shot_click", 1.0f);
        setP("shot_clicktime", 100.0f);
        setP("shot_hard", 0.7f);
        setP("fx_clip_on", 1);
        setP("fx_clip_type", 0);
        setP("fx_clip_drive", 0.5f);
        setP("fx_clip_ceil", -0.5f);
        setP("fx_ott_on", 1);
        setP("fx_ott_depth", 0.5f);
        setP("fx_flt_on", 1);
        setP("fx_flt_type", 1);
        setP("fx_flt_cutoff", 2200.0f);
        setP("fx_flt_res", 0.55f);
        {
            const int o[RiddimWubProcessor::kFxCount] = {0, 1, 2, 4, 5, 6, 7, 8, 9, 10, 11, 12, 3};
            for (int i = 0; i < kFxCount; ++i)
                order_[size_t(i)].store(o[i]);
        }
        setMod("fx_flt_cutoff", 3, 0.5f);
        setMod("sub_pitch", 0, 0.05f);
        setMod("oscA_pitch", 0, 0.05f);
        setMod("flt1_cutoff", 3, 0.45f);
        break;
    case 36: // Gun Digital: ruido digital, bitcrusher suave tras el clipper
        setP("oscA_table", 27);
        setP("oscA_pos", 0.35f);
        setP("oscA_voices", 2);
        setP("oscA_detune", 0.15f);
        setP("oscA_level", 0.1f);
        setP("oscA_fm", 0.3f);
        setP("oscB_level", 0.0f);
        setP("sub_level", 1.0f);
        setP("sub_octave", 0);
        setP("sub_dry", 0);
        setP("noise_type", 4);
        setP("amp_attack_ms", 0.0f);
        setP("amp_decay_ms", 1500.0f);
        setP("amp_sustain", 1.0f);
        setP("amp_release_ms", 25.0f);
        setP("menv_decay_ms", 350.0f);
        setP("menv_sustain", 0.0f);
        setP("flt1_on", 1);
        setP("flt1_type", 1);
        setP("flt1_cutoff", 160.0f);
        setP("flt1_res", 0.2f);
        setP("lfo1_div", 5);
        fillShapePreset(0, 4);
        setP("shot_level", 1.0f);
        setP("shot_drop", 2.0f);
        setP("shot_time", 25.0f);
        setP("shot_body", 90.0f);
        setP("shot_click", 1.0f);
        setP("shot_clicktime", 100.0f);
        setP("shot_hard", 0.7f);
        setP("fx_clip_on", 1);
        setP("fx_clip_type", 1);
        setP("fx_clip_drive", 0.7f);
        setP("fx_clip_ceil", -0.5f);
        setP("fx_ott_on", 1);
        setP("fx_ott_depth", 0.5f);
        setP("fx_crush_on", 1);
        setP("fx_crush_bits", 8.0f);
        setP("fx_crush_rate", 0.6f);
        setP("fx_crush_mix", 0.5f);
        setP("fx_flt_on", 1);
        setP("fx_flt_type", 1);
        setP("fx_flt_cutoff", 3600.0f);
        setP("fx_flt_res", 0.1f);
        {
            const int o[RiddimWubProcessor::kFxCount] = {0, 1, 2, 4, 5, 6, 7, 8, 9, 10, 11, 12, 3};
            for (int i = 0; i < kFxCount; ++i)
                order_[size_t(i)].store(o[i]);
        }
        setMod("fx_flt_cutoff", 3, 0.6f);
        setMod("sub_pitch", 0, 0.055f);
        setMod("oscA_pitch", 0, 0.055f);
        setMod("flt1_cutoff", 3, 0.45f);
        break;
    case 37: // Gun Sub Punch: casi todo grave, golpe seco de sub
        setP("oscA_table", 27);
        setP("oscA_pos", 0.35f);
        setP("oscA_voices", 2);
        setP("oscA_detune", 0.15f);
        setP("oscA_level", 0.05f);
        setP("oscA_fm", 0.3f);
        setP("oscB_level", 0.0f);
        setP("sub_level", 1.0f);
        setP("sub_octave", -1);
        setP("sub_dry", 0);
        setP("noise_type", 0);
        setP("amp_attack_ms", 0.0f);
        setP("amp_decay_ms", 1500.0f);
        setP("amp_sustain", 1.0f);
        setP("amp_release_ms", 25.0f);
        setP("menv_decay_ms", 350.0f);
        setP("menv_sustain", 0.0f);
        setP("flt1_on", 1);
        setP("flt1_type", 1);
        setP("flt1_cutoff", 110.0f);
        setP("flt1_res", 0.2f);
        setP("lfo1_div", 5);
        fillShapePreset(0, 4);
        setP("shot_level", 0.6f);
        setP("shot_drop", 3.0f);
        setP("shot_time", 35.0f);
        setP("shot_body", 70.0f);
        setP("shot_click", 0.5f);
        setP("shot_clicktime", 100.0f);
        setP("shot_hard", 0.7f);
        setP("fx_clip_on", 1);
        setP("fx_clip_type", 0);
        setP("fx_clip_drive", 0.35f);
        setP("fx_clip_ceil", -0.5f);
        setP("fx_ott_on", 1);
        setP("fx_ott_depth", 0.3f);
        setP("fx_flt_on", 1);
        setP("fx_flt_type", 1);
        setP("fx_flt_cutoff", 1800.0f);
        setP("fx_flt_res", 0.1f);
        {
            const int o[RiddimWubProcessor::kFxCount] = {0, 1, 2, 4, 5, 6, 7, 8, 9, 10, 11, 12, 3};
            for (int i = 0; i < kFxCount; ++i)
                order_[size_t(i)].store(o[i]);
        }
        setMod("fx_flt_cutoff", 3, 0.6f);
        setMod("sub_pitch", 0, 0.04f);
        setMod("oscA_pitch", 0, 0.04f);
        setMod("flt1_cutoff", 3, 0.45f);
        break;
    case 38: // Gun Double: ametralladora doble, LFO 1/16 mas lento y pitch mayor
        setP("oscA_table", 27);
        setP("oscA_pos", 0.35f);
        setP("oscA_voices", 2);
        setP("oscA_detune", 0.15f);
        setP("oscA_level", 0.1f);
        setP("oscA_fm", 0.3f);
        setP("oscB_level", 0.0f);
        setP("sub_level", 1.0f);
        setP("sub_octave", 0);
        setP("sub_dry", 0);
        setP("noise_type", 0);
        setP("amp_attack_ms", 0.0f);
        setP("amp_decay_ms", 1500.0f);
        setP("amp_sustain", 1.0f);
        setP("amp_release_ms", 25.0f);
        setP("menv_decay_ms", 350.0f);
        setP("menv_sustain", 0.0f);
        setP("flt1_on", 1);
        setP("flt1_type", 1);
        setP("flt1_cutoff", 160.0f);
        setP("flt1_res", 0.2f);
        setP("lfo1_div", 4);
        fillShapePreset(0, 4);
        setP("shot_level", 1.0f);
        setP("shot_drop", 2.2f);
        setP("shot_time", 25.0f);
        setP("shot_body", 110.0f);
        setP("shot_click", 1.0f);
        setP("shot_clicktime", 100.0f);
        setP("shot_hard", 0.7f);
        setP("fx_clip_on", 1);
        setP("fx_clip_type", 0);
        setP("fx_clip_drive", 0.55f);
        setP("fx_clip_ceil", -0.5f);
        setP("fx_ott_on", 1);
        setP("fx_ott_depth", 0.5f);
        setP("fx_flt_on", 1);
        setP("fx_flt_type", 1);
        setP("fx_flt_cutoff", 3600.0f);
        setP("fx_flt_res", 0.1f);
        {
            const int o[RiddimWubProcessor::kFxCount] = {0, 1, 2, 4, 5, 6, 7, 8, 9, 10, 11, 12, 3};
            for (int i = 0; i < kFxCount; ++i)
                order_[size_t(i)].store(o[i]);
        }
        setMod("fx_flt_cutoff", 3, 0.6f);
        setMod("sub_pitch", 0, 0.08f);
        setMod("oscA_pitch", 0, 0.08f);
        setMod("flt1_cutoff", 3, 0.45f);
        break;
    case 39: // Gun Rattle: traqueteo rapido 1/32, ruido de vinilo, disparo corto
        setP("oscA_table", 27);
        setP("oscA_pos", 0.35f);
        setP("oscA_voices", 2);
        setP("oscA_detune", 0.15f);
        setP("oscA_level", 0.05f);
        setP("oscA_fm", 0.3f);
        setP("oscB_level", 0.0f);
        setP("sub_level", 1.0f);
        setP("sub_octave", 0);
        setP("sub_dry", 0);
        setP("noise_type", 4);
        setP("amp_attack_ms", 0.0f);
        setP("amp_decay_ms", 1500.0f);
        setP("amp_sustain", 1.0f);
        setP("amp_release_ms", 25.0f);
        setP("menv_decay_ms", 350.0f);
        setP("menv_sustain", 0.0f);
        setP("flt1_on", 1);
        setP("flt1_type", 1);
        setP("flt1_cutoff", 160.0f);
        setP("flt1_res", 0.2f);
        setP("lfo1_div", 5);
        fillShapePreset(0, 0);
        setP("shot_level", 1.0f);
        setP("shot_drop", 2.0f);
        setP("shot_time", 18.0f);
        setP("shot_body", 55.0f);
        setP("shot_click", 0.9f);
        setP("shot_clicktime", 100.0f);
        setP("shot_hard", 0.8f);
        setP("fx_clip_on", 1);
        setP("fx_clip_type", 0);
        setP("fx_clip_drive", 0.5f);
        setP("fx_clip_ceil", -0.5f);
        setP("fx_ott_on", 1);
        setP("fx_ott_depth", 0.5f);
        setP("fx_flt_on", 1);
        setP("fx_flt_type", 1);
        setP("fx_flt_cutoff", 4200.0f);
        setP("fx_flt_res", 0.1f);
        {
            const int o[RiddimWubProcessor::kFxCount] = {0, 1, 2, 4, 5, 6, 7, 8, 9, 10, 11, 12, 3};
            for (int i = 0; i < kFxCount; ++i)
                order_[size_t(i)].store(o[i]);
        }
        setMod("fx_flt_cutoff", 3, 0.6f);
        setMod("sub_pitch", 0, 0.03f);
        setMod("oscA_pitch", 0, 0.03f);
        setMod("flt1_cutoff", 3, 0.45f);
        break;
    default: // caída de sub con glide
        setP("oscA_level", 0.3f);
        setP("oscA_voices", 1);
        setP("oscA_pos", 0.1f);
        setP("sub_level", 1.0f);
        setP("glide_ms", 140.0f);
        setP("legato", 1);
        setP("flt1_on", 1);
        setP("flt1_type", 1);
        setP("flt1_cutoff", 260.0f);
        setP("flt1_res", 0.2f);
        setP("sub_direct", 1);
        setP("fx_dist_on", 1);
        setP("fx_dist_drive", 0.15f);
        setP("fx_eq_on", 1);
        setP("fx_eq_low", 2.0f);
        break;
    }
    apvts.state.setProperty("rdw_preset", names[index], nullptr);
    syncExtraToState();
    sendChangeMessage();
}

juce::File RiddimWubProcessor::userPresetDir() const
{
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("RiddimWub").getChildFile("Presets");
}

juce::Array<juce::File> RiddimWubProcessor::userPresetFiles() const
{
    juce::Array<juce::File> files;
    const auto dir = userPresetDir();
    if (dir.isDirectory())
        files = dir.findChildFiles(juce::File::findFiles, false, "*.rdwpreset");
    files.sort();
    return files;
}

bool RiddimWubProcessor::saveUserPreset(const juce::String& name)
{
    const auto clean = juce::File::createLegalFileName(name.trim());
    if (clean.isEmpty())
        return false;
    const auto dir = userPresetDir();
    if (!dir.createDirectory())
        return false;
    apvts.state.setProperty("rdw_preset", clean, nullptr);
    syncExtraToState();
    if (auto xml = apvts.copyState().createXml())
        return xml->writeTo(dir.getChildFile(clean + ".rdwpreset"));
    return false;
}

bool RiddimWubProcessor::loadUserPreset(const juce::File& file)
{
    auto xml = juce::XmlDocument::parse(file);
    if (xml == nullptr || !xml->hasTagName(apvts.state.getType()))
        return false;
    resetToDefaults();
    apvts.replaceState(juce::ValueTree::fromXml(*xml));
    apvts.state.setProperty("rdw_preset", file.getFileNameWithoutExtension(), nullptr);
    loadExtraFromState();
    return true;
}

juce::String RiddimWubProcessor::currentPresetName() const
{
    const auto n = apvts.state.getProperty("rdw_preset").toString();
    return n.isEmpty() ? juce::String("Init") : n;
}

// Punto de entrada del plugin
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new RiddimWubProcessor();
}
