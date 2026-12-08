// Pruebas del núcleo DSP (sin JUCE). Se ejecutan con: ctest --output-on-failure
#include "dsp/Engine.h"
#include "dsp/Lfo.h"

#include <cstdio>
#include <set>
#include <vector>

static int g_failures = 0;
#define CHECK(cond, msg)                                                       \
    do                                                                         \
    {                                                                          \
        if (!(cond))                                                           \
        {                                                                      \
            std::printf("  FALLO: %s (línea %d)\n", msg, __LINE__);            \
            ++g_failures;                                                      \
        }                                                                      \
    } while (0)

static rdw::Params cleanParams()
{
    rdw::Params p;
    p.voices = 1;
    p.subLevel = 0.0f;
    p.oscLevel = 1.0f;
    p.master = 1.0f;
    p.attackMs = 0.0f;
    p.decayMs = 5.0f;
    p.sustain = 1.0f;
    p.glideMs = 0.0f;
    p.oscPos = 0.0f;
    return p;
}

static std::vector<float> renderNote(double sr, int note, int n, const rdw::Params& p)
{
    rdw::MonoSynth s;
    s.prepare(sr);
    s.setParams(p);
    s.noteOn(note, 1.0f);
    std::vector<float> warm(4096);
    s.render(warm.data(), 4096);
    std::vector<float> out(static_cast<size_t>(n), 0.0f);
    s.render(out.data(), n);
    return out;
}

// Energía fuera de los armónicos respecto a la energía de los armónicos, en dB.
// Un valor muy negativo significa poco aliasing o ruido de interpolación.
static double inharmonicDb(double sr, int note, float pos, float w1 = 0.0f, float w2 = 0.0f)
{
    constexpr int N = 65536;
    auto p = cleanParams();
    p.oscPos = pos;
    p.warpA1 = w1;
    p.warpA2 = w2;
    const auto x = renderNote(sr, note, N, p);

    std::vector<std::complex<double>> a(N);
    for (int i = 0; i < N; ++i)
    {
        // Blackman-Harris de 4 términos: lóbulos laterales por debajo de -92 dB
        const double t = 2.0 * rdw::kPi * i / (N - 1);
        const double w = 0.35875 - 0.48829 * std::cos(t) + 0.14128 * std::cos(2.0 * t) - 0.01168 * std::cos(3.0 * t);
        a[size_t(i)] = std::complex<double>(double(x[size_t(i)]) * w, 0.0);
    }
    rdw::fft(a, false);

    const double f0 = 440.0 * std::pow(2.0, (note - 69) / 12.0);
    const double binHz = sr / N;
    std::vector<char> isHarm(N / 2, 0);
    for (int i = 0; i < 8; ++i)
        isHarm[size_t(i)] = 1; // continua
    for (int h = 1; h * f0 < sr / 2.0; ++h)
    {
        const int c = int(std::lround(h * f0 / binHz));
        for (int k = c - 8; k <= c + 8; ++k)
            if (k >= 0 && k < N / 2)
                isHarm[size_t(k)] = 1;
    }
    double eh = 1e-30, en = 1e-30;
    for (int k = 0; k < N / 2; ++k)
    {
        const double e = std::norm(a[size_t(k)]);
        (isHarm[size_t(k)] ? eh : en) += e;
    }
    return 10.0 * std::log10(en / eh);
}

static bool allFinite(const std::vector<float>& v, float limit)
{
    for (float s : v)
        if (!std::isfinite(s) || std::abs(s) > limit)
            return false;
    return true;
}

static void testBank()
{
    std::printf("Banco de tablas\n");
    rdw::WavetableBank bank;
    bool finite = true, guard = true;
    float peak0 = 0.0f;
    for (int tab = 0; tab < rdw::WavetableBank::kTables; ++tab)
    for (int f = 0; f < rdw::WavetableBank::kFrames; ++f)
        for (int m = 0; m < rdw::WavetableBank::kMips; ++m)
        {
            const float* t = bank.table(tab, f, m);
            for (int i = 0; i <= rdw::WavetableBank::kSize; ++i)
                finite = finite && std::isfinite(t[i]);
            guard = guard && t[rdw::WavetableBank::kSize] == t[0];
            if (m == 0)
                for (int i = 0; i < rdw::WavetableBank::kSize; ++i)
                    peak0 = std::max(peak0, std::abs(t[i]));
        }
    CHECK(finite, "todas las muestras son finitas");
    CHECK(guard, "la muestra extra repite la primera");
    CHECK(peak0 > 0.99f && peak0 < 1.01f, "el pico de cada cuadro está normalizado a 1");
}

static void testSilence()
{
    std::printf("Silencio sin notas\n");
    rdw::MonoSynth s;
    s.prepare(48000.0);
    std::vector<float> out(1024, 1.0f);
    s.render(out.data(), 1024);
    bool zero = true;
    for (float v : out)
        zero = zero && v == 0.0f;
    CHECK(zero, "sin notas la salida es exactamente cero");
    CHECK(!s.isActive(), "sin notas el motor está inactivo");
}

static void testSound()
{
    std::printf("Sonido básico\n");
    rdw::Params p;
    auto x = renderNote(48000.0, 48, 8192, p);
    double rms = 0.0;
    float peak = 0.0f;
    for (float v : x)
    {
        rms += double(v) * v;
        peak = std::max(peak, std::abs(v));
    }
    rms = std::sqrt(rms / double(x.size()));
    std::printf("  RMS %.3f, pico %.3f\n", rms, double(peak));
    CHECK(rms > 0.02, "la nota suena");
    CHECK(peak <= 1.0f, "no pasa de 0 dBFS con los valores por defecto");
}

static void testAliasing()
{
    std::printf("Aliasing (energía inarmónica respecto a los armónicos)\n");
    const double rates[] = {44100.0, 48000.0, 96000.0};
    const int notes[] = {36, 60, 84, 96, 107};
    for (double sr : rates)
        for (int note : notes)
            for (float pos : {0.0f, 0.5f, 1.0f})
            {
                const double db = inharmonicDb(sr, note, pos);
                std::printf("  sr %6.0f  nota %3d  pos %.1f  %7.1f dB\n", sr, note, double(pos), db);
                CHECK(db < -70.0, "el contenido inarmónico queda por debajo de -70 dB");
            }
}

static void testBlockSizes()
{
    std::printf("Independencia del tamaño de bloque\n");
    rdw::Params p;
    p.voices = 5;
    rdw::MonoSynth a, b;
    a.prepare(44100.0);
    b.prepare(44100.0);
    a.setParams(p);
    b.setParams(p);
    a.noteOn(45, 0.9f);
    b.noteOn(45, 0.9f);
    const int N = 4096;
    std::vector<float> xa(N), xb(N);
    a.render(xa.data(), N);
    const int chunks[] = {1, 7, 64, 333, 1, 2, 500};
    int pos = 0, ci = 0;
    while (pos < N)
    {
        const int n = std::min(chunks[ci++ % 7], N - pos);
        b.render(xb.data() + pos, n);
        pos += n;
    }
    float maxDiff = 0.0f;
    for (int i = 0; i < N; ++i)
        maxDiff = std::max(maxDiff, std::abs(xa[size_t(i)] - xb[size_t(i)]));
    CHECK(maxDiff < 1.0e-6f, "el resultado es el mismo con cualquier tamaño de bloque");
}

static void testGlide()
{
    std::printf("Glide\n");
    rdw::MonoSynth s;
    s.prepare(48000.0);
    auto p = cleanParams();
    p.glideMs = 100.0f;
    s.setParams(p);
    std::vector<float> buf(48000);
    s.noteOn(60, 1.0f);
    s.render(buf.data(), 480);
    s.noteOn(72, 1.0f);
    s.render(buf.data(), 480);
    const double mid = s.currentSemitone();
    CHECK(mid > 60.5 && mid < 71.5, "a los 10 ms el tono va a medio camino");
    s.render(buf.data(), 48000);
    CHECK(std::abs(s.currentSemitone() - 72.0) < 0.01, "al final llega a la nota destino");
}

static void testEnvelopeAndIdle()
{
    std::printf("Envolvente y silencio tras soltar\n");
    rdw::MonoSynth s;
    s.prepare(44100.0);
    s.setParams(rdw::Params{});
    s.noteOn(40, 1.0f);
    std::vector<float> buf(44100);
    s.render(buf.data(), 1000);
    CHECK(s.isActive(), "activo con la nota pulsada");
    s.noteOff(40);
    s.render(buf.data(), 44100);
    CHECK(!s.isActive(), "inactivo después del release");
    bool zero = true;
    for (int i = 44100 - 100; i < 44100; ++i)
        zero = zero && buf[size_t(i)] == 0.0f;
    CHECK(zero, "al final la salida es exactamente cero (sin gastar CPU)");
}

static void testLegatoStack()
{
    std::printf("Pila de notas\n");
    rdw::MonoSynth s;
    s.prepare(44100.0);
    auto p = cleanParams();
    p.legato = true;
    s.setParams(p);
    std::vector<float> buf(512);
    s.noteOn(50, 1.0f);
    s.noteOn(55, 1.0f);
    s.render(buf.data(), 512);
    s.noteOff(55);
    s.render(buf.data(), 512);
    CHECK(s.isActive(), "al soltar la última nota sigue sonando la anterior");
    s.noteOff(50);
    s.render(buf.data(), 512);
    s.allNotesOff();
    CHECK(true, "sin errores al vaciar la pila");
}

static void testExtremes()
{
    std::printf("Valores extremos\n");
    const double rates[] = {8000.0, 22050.0, 44100.0, 48000.0, 96000.0, 192000.0};
    const int notes[] = {0, 24, 60, 100, 127};
    rdw::Params p;
    p.voices = 7;
    p.detune = 1.0f;
    p.blend = 1.0f;
    p.oscLevel = 1.0f;
    p.subLevel = 1.0f;
    p.master = 1.0f;
    p.glideMs = 0.0f;
    bool ok = true;
    for (double sr : rates)
        for (int note : notes)
            for (float pos : {0.0f, 0.5f, 1.0f})
            {
                p.oscPos = pos;
                ok = ok && allFinite(renderNote(sr, note, 8192, p), 1.0f);
            }
    CHECK(ok, "la salida siempre es finita y está entre -1 y 1");
}


// ---- Fase 2: Osc B, ruido, sub, afinación y mezclador ----
static void renderStereoNote(double sr, int note, int n, const rdw::Params& p, std::vector<float>& l, std::vector<float>& r)
{
    rdw::MonoSynth s;
    s.prepare(sr, p);
    s.setParams(p);
    s.noteOn(note, 1.0f);
    std::vector<float> wl(4096), wr(4096);
    s.renderStereo(wl.data(), wr.data(), 4096);
    l.assign(static_cast<size_t>(n), 0.0f);
    r.assign(static_cast<size_t>(n), 0.0f);
    s.renderStereo(l.data(), r.data(), n);
}

static double rmsOf(const std::vector<float>& v)
{
    double a = 0.0;
    for (float x : v)
        a += double(x) * x;
    return std::sqrt(a / double(v.size()));
}

static int crossings(const std::vector<float>& v)
{
    int c = 0;
    for (size_t i = 1; i < v.size(); ++i)
        if (v[i - 1] < 0.0f && v[i] >= 0.0f)
            ++c;
    return c;
}

static void testPhase2()
{
    std::printf("Fase 2: Osc B, ruido, afinación y mezclador\n");
    std::vector<float> l, r, l2, r2;

    // Valores por defecto: el sonido de la fase 1 no cambia y es idéntico en ambos canales
    auto p = cleanParams();
    renderStereoNote(48000.0, 45, 8192, p, l, r);
    bool same = true;
    for (size_t i = 0; i < l.size(); ++i)
        same = same && std::abs(l[i] - r[i]) < 1.0e-6f; // tolerancia: el compilador puede fusionar operaciones distinto en cada canal
    CHECK(same, "con pan al centro los dos canales son iguales");

    // Osc B suma energía y puede estar en otra afinación
    auto pb = p;
    pb.oscLevel = 0.0f;
    pb.bLevel = 1.0f;
    pb.bPos = 0.0f;
    renderStereoNote(48000.0, 45, 16384, pb, l, r);
    const int base = crossings(l);
    pb.tuneB.oct = 1;
    renderStereoNote(48000.0, 45, 16384, pb, l2, r2);
    std::printf("  cruces por cero B: %d -> %d (una octava arriba)\n", base, crossings(l2));
    CHECK(rmsOf(l) > 0.02, "el Osc B suena");
    CHECK(std::abs(crossings(l2) - 2 * base) <= 2, "Oct +1 duplica la frecuencia");

    // Semitonos y cents: +12 semitonos = +1 octava; +1200 cents no existe (límite 100)
    pb.tuneB.oct = 0;
    pb.tuneB.semi = 12;
    renderStereoNote(48000.0, 45, 16384, pb, l2, r2);
    CHECK(std::abs(crossings(l2) - 2 * base) <= 2, "Semi +12 duplica la frecuencia");

    // Ruido
    auto pn = p;
    pn.oscLevel = 0.0f;
    pn.noiseLevel = 1.0f;
    pn.noiseTone = 1.0f;
    renderStereoNote(48000.0, 45, 8192, pn, l, r);
    const double white = rmsOf(l);
    pn.noiseTone = 0.0f;
    const int whiteCross = crossings(l);
    renderStereoNote(48000.0, 45, 8192, pn, l, r);
    std::printf("  ruido RMS blanco %.3f, oscuro %.3f\n", white, rmsOf(l));
    CHECK(white > 0.02, "el ruido suena");
    CHECK(crossings(l) < whiteCross / 3, "con Tono bajo el ruido es más grave (menos cruces por cero)");
    CHECK(rmsOf(l) > white * 0.5 && rmsOf(l) < white * 1.5, "el volumen del ruido no cambia con el Tono");

    // Sub: octava -2 tiene la mitad de frecuencia que octava -1
    auto ps = p;
    ps.oscLevel = 0.0f;
    ps.subLevel = 1.0f;
    renderStereoNote(48000.0, 45, 32768, ps, l, r);
    const int s1 = crossings(l);
    ps.subOct = -2;
    renderStereoNote(48000.0, 45, 32768, ps, l, r);
    CHECK(std::abs(crossings(l) * 2 - s1) <= 2, "Sub -2 octavas va a la mitad que -1 octava");

    // Pan duro y mute
    auto pp = p;
    pp.pan[0] = 1.0f;
    renderStereoNote(48000.0, 45, 8192, pp, l, r);
    CHECK(rmsOf(l) < 1e-4 && rmsOf(r) > 0.02, "pan a la derecha deja el canal izquierdo en silencio");
    pp.pan[0] = -1.0f;
    renderStereoNote(48000.0, 45, 8192, pp, l, r);
    CHECK(rmsOf(r) < 1e-4 && rmsOf(l) > 0.02, "pan a la izquierda deja el canal derecho en silencio");
    pp.pan[0] = 0.0f;
    pp.mute[0] = true;
    renderStereoNote(48000.0, 45, 8192, pp, l, r);
    CHECK(rmsOf(l) < 1e-4 && rmsOf(r) < 1e-4, "mute silencia la fuente");

    // Fase inicial y fase aleatoria
    auto pf = p;
    renderStereoNote(48000.0, 45, 2048, pf, l, r);
    pf.tuneA.phase = 0.5f;
    renderStereoNote(48000.0, 45, 2048, pf, l2, r2);
    double diff = 0.0;
    for (size_t i = 0; i < l.size(); ++i)
        diff += std::abs(double(l[i]) - double(l2[i]));
    CHECK(diff > 1.0, "la fase inicial cambia la forma de arranque");
    pf.tuneA.phase = 0.0f;
    pf.tuneA.rand = 1.0f;
    renderStereoNote(48000.0, 45, 2048, pf, l2, r2);
    diff = 0.0;
    for (size_t i = 0; i < l.size(); ++i)
        diff += std::abs(double(l[i]) - double(l2[i]));
    CHECK(diff > 1.0, "la fase aleatoria cambia la forma de arranque");

    // Todo al máximo, en todas las frecuencias de muestreo: siempre finito y dentro de rango
    rdw::Params e;
    e.voices = e.bVoices = 7;
    e.detune = e.bDetune = 1.0f;
    e.blend = e.bBlend = 1.0f;
    e.oscLevel = e.bLevel = e.subLevel = e.noiseLevel = 1.0f;
    e.master = 1.0f;
    e.glideMs = 0.0f;
    e.pan = {{-1.0f, 1.0f, 0.3f, -0.4f}};
    e.tuneA.oct = 4;
    e.tuneB.oct = -4;
    e.tuneA.fine = 100.0f;
    e.tuneB.semi = 12;
    bool ok = true;
    for (double sr : {8000.0, 44100.0, 48000.0, 192000.0})
        for (int note : {0, 60, 127})
        {
            renderStereoNote(sr, note, 8192, e, l, r);
            ok = ok && allFinite(l, 1.0f) && allFinite(r, 1.0f);
        }
    CHECK(ok, "con todo al máximo la salida sigue siendo finita y entre -1 y 1");
}

// ---- Fases 3 a 5: filtros, LFO, efectos ----
static double tone(const std::vector<float>& v, double f, double sr)
{
    // Goertzel: amplitud de una frecuencia en la señal
    double re = 0.0, im = 0.0;
    for (size_t i = 0; i < v.size(); ++i)
    {
        const double w = 2.0 * rdw::kPi * f * double(i) / sr;
        re += double(v[i]) * std::cos(w);
        im += double(v[i]) * std::sin(w);
    }
    return 2.0 * std::sqrt(re * re + im * im) / double(v.size());
}

static std::vector<float> sine(double f, double sr, int n, float amp = 0.3f)
{
    std::vector<float> v(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i)
        v[size_t(i)] = amp * float(std::sin(2.0 * rdw::kPi * f * i / sr));
    return v;
}

static std::vector<float> noiseBuf(int n, uint32_t seed = 12345, float amp = 0.3f)
{
    rdw::Rng r;
    r.s = seed;
    std::vector<float> v(static_cast<size_t>(n));
    for (auto& x : v)
        x = amp * r.nextBipolar();
    return v;
}

static std::vector<float> runFilter(const rdw::FilterParams& p, std::vector<float> in, double sr)
{
    rdw::StereoFilter f;
    f.prepare(sr);
    f.setParams(p);
    f.snapCutoff();
    auto r = in;
    for (size_t i = 0; i < in.size(); i += 256)
    {
        const int m = int(std::min<size_t>(256, in.size() - i));
        f.process(in.data() + i, r.data() + i, m);
    }
    return in;
}

static std::vector<float> tail(const std::vector<float>& v)
{
    return std::vector<float>(v.begin() + long(v.size() / 2), v.end());
}

static void testFilters()
{
    std::printf("Filtros\n");
    const double sr = 48000.0;
    rdw::FilterParams p;
    p.on = true;
    p.cutoff = 1000.0f;
    p.res = 0.0f;

    p.type = rdw::kLowpass;
    const double lo = tone(tail(runFilter(p, sine(100, sr, 48000), sr)), 100, sr);
    const double hi = tone(tail(runFilter(p, sine(8000, sr, 48000), sr)), 8000, sr);
    std::printf("  LP 1k: 100 Hz %.3f, 8 kHz %.4f\n", lo, hi);
    CHECK(lo > 0.27, "el pasa-bajos deja pasar las graves");
    CHECK(hi < 0.3 * 0.03, "el pasa-bajos corta las agudas (más de 30 dB)");

    p.type = rdw::kHighpass;
    const double lo2 = tone(tail(runFilter(p, sine(100, sr, 48000), sr)), 100, sr);
    const double hi2 = tone(tail(runFilter(p, sine(8000, sr, 48000), sr)), 8000, sr);
    CHECK(hi2 > 0.27 && lo2 < 0.3 * 0.03, "el pasa-altos hace lo contrario");

    p.type = rdw::kBandpass;
    p.res = 0.5f;
    const double mid = tone(tail(runFilter(p, sine(1000, sr, 48000), sr)), 1000, sr);
    const double far = tone(tail(runFilter(p, sine(8000, sr, 48000), sr)), 8000, sr);
    CHECK(mid > 5.0 * far, "el pasa-banda deja pasar su frecuencia central");

    // Mezcla 0 = sin efecto
    p.type = rdw::kLowpass;
    p.mix = 0.0f;
    const auto dry = runFilter(p, sine(8000, sr, 4096), sr);
    const auto ref = sine(8000, sr, 4096);
    double d = 0.0;
    for (size_t i = 0; i < ref.size(); ++i)
        d = std::max(d, double(std::abs(dry[i] - ref[i])));
    CHECK(d < 1e-6, "con Mix 0 el filtro no cambia la señal");

    // Formante: la vocal A pone energía cerca de 800 Hz y la I cerca de 2300 Hz
    p.type = rdw::kFormant;
    p.mix = 1.0f;
    p.cutoff = 1000.0f;
    p.res = 0.3f;
    p.vowel = 0.0f;
    const auto a = tail(runFilter(p, noiseBuf(96000), sr));
    p.vowel = 0.5f * 1.0f; // la 'I' está en 2/4
    const auto iv = tail(runFilter(p, noiseBuf(96000), sr));
    const double aLow = tone(a, 800, sr), aHigh = tone(a, 2300, sr);
    const double iLow = tone(iv, 400, sr), iHigh = tone(iv, 2300, sr);
    std::printf("  formante A: 800 Hz %.4f / 2300 Hz %.4f ; I: 400 Hz %.4f / 2300 Hz %.4f\n", aLow, aHigh, iLow, iHigh);
    CHECK(aLow > 2.0 * aHigh, "la vocal A tiene energía en 800 Hz");
    CHECK(iHigh > 1.5 * tone(iv, 1000, sr), "la vocal I resalta 2300 Hz");

    // Todos los tipos con valores extremos siguen siendo finitos
    bool ok = true;
    for (int type = 0; type < 5; ++type)
        for (double rate : {8000.0, 48000.0, 192000.0})
            for (float cut : {20.0f, 500.0f, 20000.0f})
                for (float res : {0.0f, 1.0f})
                {
                    rdw::FilterParams q;
                    q.on = true;
                    q.type = type;
                    q.cutoff = cut;
                    q.res = res;
                    q.drive = 1.0f;
                    q.vowel = 0.7f;
                    ok = ok && allFinite(runFilter(q, noiseBuf(8192, 99, 0.9f), rate), 100.0f);
                }
    CHECK(ok, "los filtros nunca devuelven NaN ni valores enormes");
}

static void testFilterInEngine()
{
    std::printf("Filtros dentro del motor y Sub directo\n");
    auto p = cleanParams();
    p.oscLevel = 0.0f;
    p.subLevel = 1.0f;
    std::vector<float> l, r;
    renderStereoNote(48000.0, 45, 8192, p, l, r);
    const double plain = rmsOf(l);
    p.f1.on = true;
    p.f1.type = rdw::kHighpass;
    p.f1.cutoff = 8000.0f;
    renderStereoNote(48000.0, 45, 8192, p, l, r);
    const double filtered = rmsOf(l);
    p.subDirect = true;
    renderStereoNote(48000.0, 45, 8192, p, l, r);
    const double direct = rmsOf(l);
    std::printf("  sub: sin filtro %.3f, con HP %.4f, directo %.3f\n", plain, filtered, direct);
    CHECK(filtered < 0.1 * plain, "un pasa-altos alto quita el sub");
    CHECK(direct > 0.9 * plain, "con Sub directo el sub se salta los filtros");

    // En paralelo y en serie siguen sonando y son finitos
    auto q = cleanParams();
    q.f1.on = q.f2.on = true;
    q.f1.type = rdw::kLowpass;
    q.f2.type = rdw::kFormant;
    q.f1.cutoff = 2000.0f;
    q.f1.res = 0.8f;
    q.parallel = true;
    renderStereoNote(48000.0, 40, 8192, q, l, r);
    CHECK(rmsOf(l) > 0.005 && allFinite(l, 1.0f), "filtros en paralelo");
    q.parallel = false;
    renderStereoNote(48000.0, 40, 8192, q, l, r);
    CHECK(rmsOf(l) > 0.003 && allFinite(l, 1.0f), "filtros en serie");
}

static void testLfo()
{
    std::printf("LFO y fuentes de modulación\n");
    const double sr = 48000.0;
    std::array<std::atomic<float>, 64> table;
    for (int i = 0; i < 64; ++i)
        table[size_t(i)] = float(std::sin(2.0 * rdw::kPi * i / 64.0));
    rdw::Lfo lfo;
    lfo.prepare(sr);
    lfo.setTable(table.data());

    rdw::LfoParams p;
    p.sync = false;
    p.rateHz = 2.0f;
    lfo.noteOn(p);
    float v = 0.0f;
    for (int i = 0; i < 6000; ++i) // 0.25 s = un cuarto de ciclo a 2 Hz (en bloques de 32 muestras ≈ 187 bloques)
        if (i % 32 == 0)
            lfo.advance(32, 140.0, p), v = lfo.value();
    std::printf("  seno 2 Hz a ~0.12 s: %.3f\n", v);
    CHECK(std::abs(v - std::sin(2.0 * rdw::kPi * 2.0 * (6000 / 32 * 32) / sr)) < 0.1, "el LFO sigue su tabla a la velocidad pedida");

    // Sincronía: 1/4 a 120 BPM = 2 Hz; punteado y tresillo
    rdw::LfoParams q;
    q.sync = true;
    q.div = 2;
    CHECK(std::abs(rdw::lfoHz(q, 120.0) - 2.0) < 1e-9, "1/4 a 120 BPM son 2 Hz");
    q.dot = true;
    CHECK(std::abs(rdw::lfoHz(q, 120.0) - 2.0 / 1.5) < 1e-9, "1/4 punteado es 1.5 veces más lento");
    q.dot = false;
    q.trip = true;
    CHECK(std::abs(rdw::lfoHz(q, 120.0) - 3.0) < 1e-9, "1/4 de tresillo es 1.5 veces más rápido");

    // Modo ENV: una sola pasada y se queda en el final
    std::array<std::atomic<float>, 64> ramp;
    for (int i = 0; i < 64; ++i)
        ramp[size_t(i)] = -1.0f + 2.0f * float(i) / 63.0f;
    rdw::Lfo e;
    e.prepare(sr);
    e.setTable(ramp.data());
    rdw::LfoParams ep;
    ep.sync = false;
    ep.rateHz = 10.0f;
    ep.mode = rdw::kLfoEnv;
    e.noteOn(ep);
    for (int i = 0; i < 100; ++i)
        e.advance(480, 140.0, ep); // 1 s
    CHECK(e.value() > 0.9f, "en modo ENV el LFO se queda al final de la forma");

    // Delay y Rise
    rdw::LfoParams dp;
    dp.sync = false;
    dp.rateHz = 5.0f;
    dp.delayMs = 500.0f;
    rdw::Lfo d;
    d.prepare(sr);
    d.setTable(table.data());
    d.noteOn(dp);
    for (int i = 0; i < 10; ++i)
        d.advance(480, 140.0, dp); // 100 ms
    CHECK(d.value() == 0.0f, "durante el Delay el LFO vale cero");

    // Todas las fuentes quedan en sus rangos
    rdw::ModSources ms;
    ms.prepare(sr);
    for (int i = 0; i < 3; ++i)
        ms.lfo[size_t(i)].setTable(table.data());
    ms.env.setParams(1.0f, 100.0f, 0.5f, 100.0f);
    ms.env.gateOn();
    ms.velocity = 0.8f;
    ms.wheel = 0.3f;
    ms.macro = {{0.2f, 0.9f}};
    std::array<rdw::LfoParams, 3> lp{};
    for (int i = 0; i < 200; ++i)
        ms.advance(32, 140.0, lp);
    bool ok = true;
    for (float x : ms.values)
        ok = ok && std::isfinite(x) && x >= -1.0f && x <= 1.0f;
    CHECK(ok, "las 8 fuentes de modulación están entre -1 y 1");
    CHECK(ms.values[4] == 0.8f && ms.values[6] == 0.2f && ms.values[7] == 0.9f, "Velocity y Macros pasan tal cual");
}

static std::vector<float> runRack(rdw::FxParams p, std::vector<float> in, double sr, double bpm = 140.0)
{
    rdw::FxRack rack;
    rack.prepare(sr);
    rack.setTempo(bpm);
    rack.setParams(p);
    auto l = in, r = in;
    for (size_t i = 0; i < l.size(); i += 64)
    {
        const int m = int(std::min<size_t>(64, l.size() - i));
        rack.process(l.data() + i, r.data() + i, m);
    }
    return l;
}

static void testFx()
{
    std::printf("Efectos\n");
    const double sr = 48000.0;

    // Apagados: la señal pasa idéntica
    rdw::FxParams off;
    const auto in = sine(220, sr, 4096);
    const auto same = runRack(off, in, sr);
    CHECK(same == in, "con todos los efectos apagados la señal no cambia");

    // Cada efecto solo: suena, es finito y no se pasa de rango
    const char* names[10] = {"Distorsión", "OTT", "EQ", "Filtro", "Shift", "Chorus", "Flanger", "Phaser", "Delay", "Reverb"};
    for (int fx = 0; fx < 10; ++fx)
    {
        rdw::FxParams p;
        bool* on[10] = {&p.dist.on, &p.ott.on, &p.eq.on, &p.flt.on, &p.shift.on,
                        &p.chorus.on, &p.flanger.on, &p.phaser.on, &p.delay.on, &p.reverb.on};
        *on[fx] = true;
        p.eq.low = 6.0f;
        p.eq.high = -6.0f;
        p.shift.hz = 50.0f;
        p.delay.mix = 0.5f;
        p.reverb.mix = 0.5f;
        p.flt.cutoff = 1000.0f;
        const auto out = runRack(p, sine(110, sr, 48000), sr);
        const double r = rmsOf(out);
        std::printf("  %-10s RMS %.3f\n", names[fx], r);
        CHECK(allFinite(out, 4.0f) && r > 0.01, "el efecto suena y es finito");
    }

    // Distorsión: ninguna de las tres curvas pasa de ±0.3 (nivel nominal) con drive máximo
    for (int mode = 0; mode < 3; ++mode)
    {
        rdw::FxParams p;
        p.dist.on = true;
        p.dist.mode = mode;
        p.dist.drive = 1.0f;
        const auto out = runRack(p, sine(220, sr, 8192, 0.3f), sr);
        float pk = 0.0f;
        for (float x : out)
            pk = std::max(pk, std::abs(x));
        CHECK(pk <= 0.3f * 1.05f, "la distorsión no pasa del nivel nominal");
    }

    // Shift: +100 Hz mueve un tono de 1000 Hz a 1100 Hz y rechaza la banda opuesta
    {
        rdw::FxParams p;
        p.shift.on = true;
        p.shift.hz = 100.0f;
        const auto out = tail(runRack(p, sine(1000, sr, 48000), sr));
        const double up = tone(out, 1100, sr), down = tone(out, 900, sr), orig = tone(out, 1000, sr);
        std::printf("  Shift +100: 1100 Hz %.3f, 900 Hz %.4f, 1000 Hz %.4f\n", up, down, orig);
        CHECK(up > 0.2 && up > 10.0 * down, "el Shift sube la frecuencia y rechaza la banda contraria");
        p.shift.hz = -100.0f;
        const auto o2 = tail(runRack(p, sine(1000, sr, 48000), sr));
        CHECK(tone(o2, 900, sr) > 10.0 * tone(o2, 1100, sr), "el Shift negativo la baja");
    }

    // Delay: un impulso vuelve a 1/4 de negra a 120 BPM = 0.5 s (aquí 1/4 = índice 3 = 1 negra = 0.5 s)
    {
        rdw::FxParams p;
        p.delay.on = true;
        p.delay.div = 3;
        p.delay.fb = 0.0f;
        p.delay.mix = 1.0f;
        std::vector<float> imp(static_cast<size_t>(sr), 0.0f);
        imp[0] = 0.3f;
        const auto out = runRack(p, imp, sr, 120.0);
        size_t idx = 1;
        for (size_t i = 100; i < out.size(); ++i)
            if (std::abs(out[i]) > std::abs(out[idx]) || idx == 1)
                idx = i;
        std::printf("  eco en la muestra %zu (esperado ~24000)\n", idx);
        CHECK(std::abs(double(idx) - 24000.0) < 200.0, "el delay respeta el tempo");
    }

    // Reverb: la cola decae y termina siendo finita
    {
        rdw::FxParams p;
        p.reverb.on = true;
        p.reverb.mix = 1.0f;
        p.reverb.size = 0.8f;
        std::vector<float> imp(static_cast<size_t>(sr * 4), 0.0f);
        imp[0] = 0.3f;
        const auto out = runRack(p, imp, sr);
        std::vector<float> early(out.begin() + 4800, out.begin() + 4800 + 9600), late(out.end() - 9600, out.end());
        std::printf("  reverb: temprano %.4f, final %.5f\n", rmsOf(early), rmsOf(late));
        CHECK(rmsOf(early) > 0.001 && rmsOf(late) < rmsOf(early), "la reverb decae");
    }

    // Orden: invertir el orden de Distorsión y Filtro cambia el resultado
    {
        rdw::FxParams p;
        p.dist.on = true;
        p.dist.drive = 0.8f;
        p.flt.on = true;
        p.flt.cutoff = 600.0f;
        const auto in2 = sine(300, sr, 8192, 0.3f);
        const auto a = runRack(p, in2, sr);
        p.order = {{3, 1, 2, 0, 4, 5, 6, 7, 8, 9}};
        const auto b = runRack(p, in2, sr);
        double diff = 0.0;
        for (size_t i = 0; i < a.size(); ++i)
            diff += std::abs(a[i] - b[i]);
        CHECK(diff > 1.0, "el orden de los efectos importa");
    }

    // Reposo: sin señal por más de 8 s el rack dice que no hay nada que procesar
    {
        rdw::FxRack rack;
        rack.prepare(sr);
        rdw::FxParams p;
        p.reverb.on = true;
        rack.setParams(p);
        std::vector<float> z(4800, 0.0f), z2(4800, 0.0f);
        CHECK(!rack.idle(), "con un efecto encendido el rack no está en reposo al inicio");
        for (int i = 0; i < 100 * 10; ++i)
            rack.process(z.data(), z2.data(), 4800);
        CHECK(rack.idle(), "sin señal durante más de 8 s el rack entra en reposo");
        rack.setParams(rdw::FxParams{});
        CHECK(rack.idle(), "sin efectos encendidos el rack está en reposo");
    }

    // Todo encendido y al máximo, en varias frecuencias de muestreo
    {
        bool ok = true;
        for (double rate : {8000.0, 44100.0, 96000.0, 192000.0})
        {
            rdw::FxParams p;
            p.dist = {true, 0, 1.0f, 1.0f};
            p.ott = {true, 1.0f, 0.0f, 1.0f};
            p.eq = {true, 12.0f, 12.0f, 8000.0f, 12.0f};
            p.flt = {true, rdw::kComb, 200.0f, 1.0f, 1.0f};
            p.shift = {true, 1000.0f, 1.0f};
            p.chorus = {true, 1.0f, 1.0f, 1.0f};
            p.flanger = {true, 1.0f, 1.0f, 1.0f, 1.0f};
            p.phaser = {true, 1.0f, 1.0f, 1.0f, 1.0f};
            p.delay = {true, 6, 1.0f, 1.0f, true};
            p.reverb = {true, 1.0f, 0.0f, 1.0f};
            const auto out = runRack(p, noiseBuf(int(rate), 7, 0.3f), rate, 40.0);
            ok = ok && allFinite(out, 1000.0f);
        }
        CHECK(ok, "con todos los efectos al máximo la salida es finita");
    }
}

static void testStereoUnison()
{
    std::printf("Unison estéreo\n");
    const auto run = [](float spread, double& corr, double& monoLossDb) {
        rdw::Params p;
        p.voices = 7;
        p.detune = 0.5f;
        p.spreadA = spread;
        p.subLevel = 0.0f;
        rdw::MonoSynth s;
        s.prepare(48000.0);
        s.setParams(p);
        s.noteOn(45, 1.0f);
        std::vector<float> w(4096), wr(4096);
        s.renderStereo(w.data(), wr.data(), 4096);
        const int n = 48000;
        std::vector<float> l(static_cast<size_t>(n), 0.0f), r(static_cast<size_t>(n), 0.0f);
        s.renderStereo(l.data(), r.data(), n);
        double ll = 0, rr = 0, lr = 0, mm = 0;
        for (int i = 0; i < n; ++i)
        {
            ll += double(l[size_t(i)]) * double(l[size_t(i)]);
            rr += double(r[size_t(i)]) * double(r[size_t(i)]);
            lr += double(l[size_t(i)]) * double(r[size_t(i)]);
            const double m = 0.5 * double(l[size_t(i)] + r[size_t(i)]);
            mm += m * m;
        }
        corr = lr / std::sqrt(ll * rr + 1e-12);
        monoLossDb = 10.0 * std::log10(mm / (0.5 * (ll + rr)) + 1e-12);
    };
    double c0, m0, c1, m1;
    run(0.0f, c0, m0);
    run(0.9f, c1, m1);
    std::printf("  spread 0: correlación %.3f; spread 0.9: correlación %.3f, mono %.2f dB\n", c0, c1, m1);
    CHECK(c0 > 0.999, "sin spread el unison es mono");
    CHECK(c1 < 0.97, "con spread las voces se abren en estéreo");
    CHECK(m1 > -3.0, "al sumar a mono no se pierde más de 3 dB");
}

static void testLfoAnchor()
{
    std::printf("LFO anclado al DAW\n");
    static std::atomic<float> tab[64];
    for (int i = 0; i < 64; ++i)
        tab[i].store(float(i) / 32.0f - 1.0f);
    rdw::Lfo l;
    l.prepare(48000.0);
    l.setTable(tab);
    rdw::LfoParams p;
    p.sync = true;
    p.div = 3; // 1/8: un ciclo cada media negra
    p.anchor = true;
    const double bpm = 120.0;
    double ppq = 3.3; // empieza fuera de rejilla
    double worst = 0.0;
    for (int b = 0; b < 3000; ++b)
    {
        if (b == 1234)
            l.noteOn(p, true); // una nota en mitad del ciclo no debe reiniciar la fase
        l.advance(32, bpm, p, ppq);
        ppq += 32.0 / 48000.0 * bpm / 60.0;
        const double cyc = ppq / 0.5;
        double d = std::abs((cyc - std::floor(cyc)) - double(l.phase()));
        d = std::min(d, 1.0 - d);
        worst = std::max(worst, d);
    }
    std::printf("  desvío máximo de fase respecto a la rejilla: %.5f ciclos\n", worst);
    CHECK(worst < 0.002, "la fase del LFO coincide con la posición musical aunque haya notas fuera de rejilla");
}

static void testLfoRetrigSmooth()
{
    std::printf("LFO sin escalones al reiniciar con una nota\n");
    static std::atomic<float> tab[64];
    for (int i = 0; i < 64; ++i)
        tab[i].store(std::sin(2.0f * 3.14159265f * float(i) / 64.0f)); // seno: parte de 0, sube y baja entero
    rdw::Lfo l;
    l.prepare(48000.0);
    l.setTable(tab);
    rdw::LfoParams p;
    p.sync = true;
    p.div = 3;
    p.anchor = false; // sin DAW: cada nota reinicia el fase
    const double bpm = 140.0;
    double worst = 0.0;
    float prev = 0.0f;
    for (int b = 0; b < 4000; ++b)
    {
        if (b % 211 == 100) // notas que no coinciden con el ciclo del LFO
            l.noteOn(p, false);
        l.advance(32, bpm, p);
        if (b > 0)
            worst = std::max(worst, double(std::abs(l.value() - prev)));
        prev = l.value();
    }
    std::printf("  salto maximo entre dos pasos de control: %.3f\n", worst);
    CHECK(worst < 0.45, "al reiniciar el LFO la modulacion no da escalones");
}

static void testSubShapes()
{
    std::printf("Formas del Sub\n");
    for (int sh = 0; sh < rdw::kSubShapes; ++sh)
    {
        double pk = 0, mean = 0, ph = 0, rms = 0;
        const double inc = 110.0 / 48000.0;
        const int n = 48000;
        bool finite = true;
        for (int i = 0; i < n; ++i)
        {
            const float v = rdw::subWave(sh, ph, inc);
            finite = finite && std::isfinite(v);
            pk = std::max(pk, double(std::abs(v)));
            mean += v;
            rms += double(v) * v;
            ph += inc;
            ph -= std::floor(ph);
        }
        mean /= n;
        rms = std::sqrt(rms / n);
        std::printf("  %-15s pico %.2f, continua %+.3f, rms %.2f\n", rdw::subShapeName(sh), pk, mean, rms);
        CHECK(finite && pk < 1.2 && pk > 0.5, "la forma del Sub es finita y de nivel razonable");
        CHECK(std::abs(mean) < 0.03, "la forma del Sub no tiene componente continua");
    }
}

static void testSubDry()
{
    std::printf("Sub limpio\n");
    const auto run = [](bool dry, bool fxOn, std::vector<float>& out) {
        rdw::Params p;
        p.oscLevel = 0.0f; // solo Sub
        p.subLevel = 0.8f;
        p.subDry = dry;
        p.f1.on = true;
        p.f1.cutoff = 300.0f;
        rdw::FxRack fx;
        fx.prepare(48000.0);
        rdw::FxParams fp;
        fp.dist.on = fxOn;
        fp.dist.drive = 1.0f;
        fp.dist.mode = 2;
        fp.ott.on = fxOn;
        fx.setParams(fp);
        rdw::MonoSynth s;
        s.prepare(48000.0);
        s.setFx(&fx);
        s.setParams(p);
        s.noteOn(36, 1.0f);
        std::vector<float> r(24000);
        out.assign(24000, 0.0f);
        for (int b = 0; b < 4; ++b) // tanda de calentamiento
            s.renderStereo(out.data(), r.data(), 24000);
    };
    std::vector<float> a, b, c;
    run(true, false, a);
    run(true, true, b);
    run(false, true, c);
    double dab = 0, dac = 0, e = 0;
    for (size_t i = 0; i < a.size(); ++i)
    {
        dab += std::pow(double(a[i]) - b[i], 2.0);
        dac += std::pow(double(a[i]) - c[i], 2.0);
        e += double(a[i]) * a[i];
    }
    std::printf("  diferencia con efectos: limpio %.5f, normal %.5f (energía %.3f)\n", dab, dac, e);
    CHECK(e > 1.0, "el Sub suena");
    CHECK(dab < 1e-6 * e, "con Sub limpio los efectos no lo tocan");
    CHECK(dac > 0.05 * e, "sin Sub limpio los efectos sí lo cambian");
}

static void testSubBass()
{
    std::printf("RBass del Sub\n");
    const double sr = 48000.0;
    // energia en una frecuencia (DFT directa)
    const auto mag = [&](const std::vector<float>& v, double f) {
        double re = 0, im = 0;
        for (size_t i = 0; i < v.size(); ++i)
        {
            const double ph = 2.0 * rdw::kPi * f * double(i) / sr;
            re += v[i] * std::cos(ph);
            im += v[i] * std::sin(ph);
        }
        return 2.0 * std::sqrt(re * re + im * im) / double(v.size());
    };
    const auto run = [&](bool on, bool orig, float intDb) {
        rdw::SubBass sb;
        sb.prepare(sr);
        rdw::SubBassParams p;
        p.on = on;
        p.original = orig;
        p.freqHz = 80.0f;
        p.intensityDb = intDb;
        sb.setParams(p);
        std::vector<float> out(48000);
        for (size_t i = 0; i < out.size(); ++i)
            out[i] = sb.process(0.5f * float(std::sin(2.0 * rdw::kPi * 40.0 * double(i) / sr)));
        return std::vector<float>(out.begin() + 24000, out.end()); // despues del arranque
    };
    const auto off = run(false, true, 0.0f), withOrig = run(true, true, 0.0f), noOrig = run(true, false, 0.0f);
    const double f1off = mag(off, 40.0), h2off = mag(off, 80.0) + mag(off, 120.0);
    const double f1on = mag(withOrig, 40.0), h2on = mag(withOrig, 80.0) + mag(withOrig, 120.0);
    const double f1no = mag(noOrig, 40.0), h2no = mag(noOrig, 80.0) + mag(noOrig, 120.0);
    std::printf("  apagado: f0 %.3f, armonicos %.4f | con original: f0 %.3f, armonicos %.3f | sin original: f0 %.3f, armonicos %.3f\n", f1off, h2off, f1on, h2on, f1no, h2no);
    bool finite = true;
    float pk = 0;
    for (float v : run(true, true, 12.0f))
    {
        finite = finite && std::isfinite(v);
        pk = std::max(pk, std::abs(v));
    }
    CHECK(f1off > 0.45 && h2off < 0.01, "apagado: el Sub pasa limpio");
    CHECK(h2on > 0.1, "encendido: aparecen armonicos (80 y 120 Hz) de un seno de 40 Hz");
    CHECK(std::abs(f1on - f1off) < 0.1, "con Original la fundamental se conserva");
    CHECK(f1no < 0.25 * f1off, "sin Original la fundamental baja mucho");
    CHECK(h2no > 0.1, "sin Original los armonicos siguen");
    CHECK(finite && pk < 1.0f, "la salida es finita y no pasa de 0 dBFS ni con +12 dB");
}

static void testFm()
{
    std::printf("FM entre osciladores\n");
    const auto mag = [](const std::vector<float>& v, double f) {
        double re = 0, im = 0;
        for (size_t i = 0; i < v.size(); ++i)
        {
            const double ph = 2.0 * rdw::kPi * f * double(i) / 48000.0;
            re += v[i] * std::cos(ph);
            im += v[i] * std::sin(ph);
        }
        return 2.0 * std::sqrt(re * re + im * im) / double(v.size());
    };
    const auto run = [&](float fm, double& h2, bool& finite) {
        rdw::Params p;
        p.oscLevel = 0.8f;
        p.subLevel = 0.0f;
        p.voices = 1;
        p.tableA = p.tableB = 7; // seno -> saw, posicion 0 = seno
        p.oscPos = p.bPos = 0.0f;
        p.bLevel = 0.0f; // B en silencio: modula igual
        p.fmA = fm;
        rdw::MonoSynth s;
        s.prepare(48000.0, p);
        s.setParams(p);
        s.noteOn(57, 1.0f);
        std::vector<float> w(48000), r(48000);
        s.renderStereo(w.data(), r.data(), 48000);
        finite = true;
        for (float v : w)
            finite = finite && std::isfinite(v);
        h2 = mag(std::vector<float>(w.begin() + 24000, w.end()), 440.0);
    };
    double h0, h3, h10;
    bool f0, f3, f10;
    run(0.0f, h0, f0);
    run(0.3f, h3, f3);
    run(1.0f, h10, f10);
    std::printf("  2º armonico: FM 0 -> %.3f, FM 0.3 -> %.3f\n", h0, h3);
    CHECK(h0 < 0.01, "sin FM el seno no tiene armonicos");
    CHECK(h3 > 0.05, "con FM aparecen bandas laterales aunque B este a nivel 0");
    CHECK(f0 && f3 && f10, "la FM es finita incluso al maximo");
}

static void testMixVolume()
{
    std::printf("Volumen de salida por fuente\n");
    const auto peak = [](float volA, float volS) {
        rdw::Params p;
        p.oscLevel = 0.8f;
        p.subLevel = 0.8f;
        p.vol[0] = volA;
        p.vol[2] = volS;
        rdw::MonoSynth s;
        s.prepare(48000.0, p);
        s.setParams(p);
        s.noteOn(48, 1.0f);
        std::vector<float> l(24000), r(24000);
        s.renderStereo(l.data(), r.data(), 24000);
        float pk = 0.0f;
        for (size_t i = 12000; i < l.size(); ++i)
            pk = std::max(pk, std::abs(l[i]));
        return pk;
    };
    const float full = peak(1.0f, 1.0f), half = peak(0.5f, 0.5f), none = peak(0.0f, 0.0f);
    std::printf("  pico: 1.0 -> %.3f, 0.5 -> %.3f, 0 -> %.5f\n", full, half, none);
    CHECK(full > 0.1f, "suena con volumen 1");
    CHECK(half < full * 0.6f && half > full * 0.4f, "volumen 0.5 baja el nivel a la mitad");
    CHECK(none < 1.0e-4f, "volumen 0 silencia las fuentes");
}

static void testPitchMod()
{
    std::printf("Pitch de los osciladores (modulable)\n");
    const auto freq = [](float pitchA) {
        rdw::Params p;
        p.oscLevel = 0.8f;
        p.subLevel = 0.0f;
        p.voices = 1;
        p.pitchA = pitchA;
        rdw::MonoSynth s;
        s.prepare(48000.0, p);
        s.setParams(p);
        s.noteOn(45, 1.0f);
        std::vector<float> l(48000), r(48000);
        s.renderStereo(l.data(), r.data(), 48000);
        int cross = 0;
        for (size_t i = 24001; i < l.size(); ++i)
            cross += (l[i - 1] < 0.0f && l[i] >= 0.0f) ? 1 : 0;
        return float(cross) * 2.0f; // cruces por segundo (la ventana es de medio segundo)
    };
    const float f0 = freq(0.0f), f12 = freq(12.0f), fm6 = freq(-6.0f);
    std::printf("  cruces/s: 0 -> %.0f, +12 -> %.0f, -6 -> %.0f\n", f0, f12, fm6);
    CHECK(f12 > f0 * 1.8f && f12 < f0 * 2.2f, "+12 semitonos duplica la frecuencia");
    CHECK(fm6 > f0 * 0.64f && fm6 < f0 * 0.78f, "-6 semitonos la reduce a 0.707 veces");
}

static void testNewFx()
{
    std::printf("Multibanda, bitcrusher y clipper\n");
    const double sr = 48000.0;
    const auto rms = [](const std::vector<float>& v, size_t a) {
        double s = 0.0;
        for (size_t i = a; i < v.size(); ++i)
            s += double(v[i]) * double(v[i]);
        return std::sqrt(s / double(v.size() - a));
    };
    const auto tone = [&](double f, float a, int n) {
        std::vector<float> v(static_cast<size_t>(n), 0.0f);
        for (int i = 0; i < n; ++i)
            v[size_t(i)] = a * float(std::sin(2.0 * rdw::kPi * f * double(i) / sr));
        return v;
    };
    // Multibanda con drive 0 en todas las bandas: la suma es plana (casi no cambia el nivel) a distintas frecuencias
    {
        rdw::MbDistortion mb;
        mb.prepare(sr);
        rdw::FxParams::MbDist p;
        p.low = p.mid = p.high = 0.0f;
        p.mix = 1.0f;
        mb.set(p);
        for (double f : {60.0, 400.0, 1500.0, 6000.0})
        {
            auto l = tone(f, 0.5f, 24000), r = l;
            mb.reset();
            mb.process(l.data(), r.data(), 24000);
            const double g = rms(l, 12000) / rms(tone(f, 0.5f, 24000), 12000);
            std::printf("  multibanda sin drive, %5.0f Hz: ganancia %.3f\n", f, g);
            CHECK(g > 0.93 && g < 1.07, "con drive 0 la multibanda es transparente");
        }
        // Drive solo en medios: el grave sigue limpio y el medio se aplana (menos pico)
        p.mid = 0.9f;
        mb.set(p);
        auto lo = tone(60.0, 0.5f, 24000), ro = lo;
        mb.reset();
        mb.process(lo.data(), ro.data(), 24000);
        CHECK(rms(lo, 12000) / rms(tone(60.0, 0.5f, 24000), 12000) > 0.93, "el drive de medios no ensucia el grave");
    }
    // Bitcrusher a 3 bits: pocos niveles distintos
    {
        rdw::Crusher c;
        rdw::FxParams::Crush p;
        p.bits = 3.0f;
        p.rate = 0.0f;
        p.mix = 1.0f;
        c.set(p);
        c.reset();
        auto l = tone(220.0, 0.9f, 8000), r = l;
        c.process(l.data(), r.data(), 8000); // el primer bloque lleva la mezcla de 0 a su valor
        l = tone(220.0, 0.9f, 8000);
        r = l;
        c.process(l.data(), r.data(), 8000);
        std::set<int> lv;
        for (size_t i = 2000; i < l.size(); ++i)
            lv.insert(int(std::lround(l[i] * 4.0f * 1000.0f)));
        std::printf("  bitcrusher 3 bits: %zu niveles distintos\n", lv.size());
        CHECK(lv.size() <= 9, "3 bits dan como mucho 8-9 niveles");
    }
    // Clipper: el pico no pasa del techo
    {
        rdw::Clipper c;
        rdw::FxParams::Clip p;
        p.drive = 1.0f;
        p.ceilDb = -6.0f;
        p.type = 0;
        p.mix = 1.0f;
        c.set(p);
        c.reset();
        auto l = tone(100.0, 0.8f, 24000), r = l;
        c.process(l.data(), r.data(), 24000);
        l = tone(100.0, 0.8f, 24000);
        r = l;
        c.process(l.data(), r.data(), 24000);
        float pk = 0.0f;
        for (size_t i = 12000; i < l.size(); ++i)
            pk = std::max(pk, std::abs(l[i]));
        std::printf("  clipper techo -6 dB: pico %.3f (esperado ~0.501)\n", pk);
        CHECK(pk < 0.56f && pk > 0.45f, "el clipper limita el pico al techo");
    }
}

static void testOtt()
{
    std::printf("OTT (3 bandas)\n");
    const double sr = 48000.0;
    const auto tone = [&](double f, float a, int n) {
        std::vector<float> v(static_cast<size_t>(n), 0.0f);
        for (int i = 0; i < n; ++i)
            v[size_t(i)] = a * float(std::sin(2.0 * rdw::kPi * f * double(i) / sr));
        return v;
    };
    const auto rmsTail = [](const std::vector<float>& v) {
        double s = 0.0;
        const size_t a = v.size() / 2;
        for (size_t i = a; i < v.size(); ++i)
            s += double(v[i]) * double(v[i]);
        return std::sqrt(s / double(v.size() - a));
    };
    // 1) Sin compresión (depth 0) las tres bandas suman plano: la respuesta no se desvía de 0 dB
    double worst = 0.0;
    for (double f : {40.0, 88.0, 200.0, 700.0, 1000.0, 1500.0, 5000.0, 15000.0})
    {
        rdw::Ott o;
        o.prepare(sr);
        rdw::FxParams::Ott p;
        p.on = true;
        p.depth = 0.0f;
        o.set(p);
        auto l = tone(f, 0.5f, 48000), r = l;
        for (int s0 = 0; s0 < 48000; s0 += 250) // por bloques, como en un anfitrión: el cambio de Depth se suaviza dentro de cada bloque
            o.process(l.data() + s0, r.data() + s0, 250);
        const double db = 20.0 * std::log10(rmsTail(l) / rmsTail(tone(f, 0.5f, 48000)));
        worst = std::max(worst, std::abs(db));
    }
    std::printf("  desviación máxima con depth 0: %.3f dB\n", worst);
    CHECK(worst < 0.3, "los cruces LR4 suman plano (±0.3 dB)");

    // 2) Comprime lo fuerte y sube lo quedo: menos diferencia de nivel entre un tono fuerte y uno débil
    for (double f : {60.0, 400.0, 4000.0})
    {
        const auto run = [&](float amp) {
            rdw::Ott o;
            o.prepare(sr);
            rdw::FxParams::Ott p;
            p.on = true;
            p.depth = 1.0f;
            p.up = 1.0f;
            p.down = 1.0f;
            p.time = 0.3f;
            o.set(p);
            auto l = tone(f, amp, 96000), r = l;
            o.process(l.data(), r.data(), int(l.size()));
            return rmsTail(l) / rmsTail(tone(f, amp, 96000));
        };
        const double loud = 20.0 * std::log10(run(1.0f)), quiet = 20.0 * std::log10(run(0.001f));
        std::printf("  %5.0f Hz: fuerte %+.1f dB, quedo %+.1f dB\n", f, loud, quiet);
        CHECK(loud < -3.0, "baja lo fuerte");
        CHECK(quiet > 6.0, "sube lo quedo");
    }

    // 2b) Un bajo sostenido no bombea: la ganancia casi no oscila dentro del ciclo (55 Hz, ajustes por defecto)
    {
        rdw::Ott o;
        o.prepare(sr);
        rdw::FxParams::Ott p;
        p.on = true;
        o.set(p);
        auto l = tone(55.0, 0.5f, 96000), r = l;
        float lo = 1e9f, hi = -1e9f;
        for (int blk = 0; blk < 96000 / 64; ++blk)
        {
            o.process(l.data() + blk * 64, r.data() + blk * 64, 64);
            if (blk > 96000 / 64 / 2)
            {
                lo = std::min(lo, o.outGainDb[0]);
                hi = std::max(hi, o.outGainDb[0]);
            }
        }
        std::printf("  rizado de ganancia en 55 Hz: %.2f dB\n", double(hi - lo));
        CHECK(hi - lo < 1.0f, "el bajo sostenido no bombea (<1 dB de rizado)");
    }
    // 2c) Silencio y ruido muy bajo (-90 dB) no se inflan
    {
        rdw::Ott o;
        o.prepare(sr);
        rdw::FxParams::Ott p;
        p.on = true;
        p.up = 1.0f;
        p.depth = 1.0f;
        o.set(p);
        std::vector<float> l(48000, 0.0f), r;
        for (size_t i = 0; i < l.size(); ++i)
            l[i] = 3.0e-5f * float((i * 2654435761u >> 8 & 0xffff) / 32768.0 - 1.0);
        r = l;
        o.process(l.data(), r.data(), int(l.size()));
        double pk = 0;
        for (float v : l)
            pk = std::max(pk, double(std::abs(v)));
        std::printf("  ruido -90 dB de entrada -> pico %.1f dB\n", 20.0 * std::log10(pk + 1e-12));
        CHECK(pk < 0.01, "el ruido de fondo no se infla por encima de -40 dB");
    }

    // 3) Sin saltos bruscos: ruido muy variable y todo al máximo no produce valores raros
    {
        rdw::Ott o;
        o.prepare(sr);
        rdw::FxParams::Ott p;
        p.on = true;
        p.depth = 1.0f;
        p.up = 1.0f;
        p.down = 1.0f;
        p.time = 0.0f;
        o.set(p);
        auto l = noiseBuf(96000, 11, 0.5f), r = l;
        for (int i = 20000; i < 30000; ++i)
            l[size_t(i)] = r[size_t(i)] = 0.0f; // silencio en medio: la subida no debe disparar el nivel
        o.process(l.data(), r.data(), int(l.size()));
        CHECK(allFinite(l, 20.0f), "salida finita y acotada con ruido y silencios");
    }
}

static void testWarp()
{
    std::printf("Warp (Bend y Sync)\n");
    std::vector<float> l, r, l2, r2;
    auto p = cleanParams();
    renderStereoNote(48000.0, 45, 4096, p, l, r);
    p.warpA1 = 0.6f;
    renderStereoNote(48000.0, 45, 4096, p, l2, r2);
    double d1 = 0.0;
    for (size_t i = 0; i < l.size(); ++i)
        d1 += std::abs(l[i] - l2[i]);
    p.warpA1 = 0.0f;
    p.warpA2 = 0.6f;
    renderStereoNote(48000.0, 45, 4096, p, l2, r2);
    double d2 = 0.0;
    for (size_t i = 0; i < l.size(); ++i)
        d2 += std::abs(l[i] - l2[i]);
    CHECK(d1 > 1.0 && d2 > 1.0, "Bend y Sync cambian la forma de onda");

    // Aliasing con warp: peor caso medido en notas medias y agudas
    double worst = -200.0;
    for (int note : {36, 48, 60, 72, 84})
        for (float w : {0.3f, 1.0f})
        {
            const double a = inharmonicDb(48000.0, note, 0.5f, w, 0.0f), b = inharmonicDb(48000.0, note, 0.5f, 0.0f, w);
            worst = std::max(worst, std::max(a, b));
        }
    std::printf("  peor ruido inarmónico con warp: %.1f dB\n", worst);
    CHECK(worst < -25.0, "el warp no llena el espectro de aliasing (límite documentado: -25 dB en notas agudas)");

    rdw::Params e;
    e.warpA1 = e.warpA2 = e.warpB1 = e.warpB2 = 1.0f;
    e.voices = e.bVoices = 7;
    e.detune = e.bDetune = 1.0f;
    e.oscLevel = e.bLevel = 1.0f;
    e.master = 1.0f;
    bool ok = true;
    for (double sr : {8000.0, 48000.0, 192000.0})
        for (int note : {0, 60, 127})
        {
            renderStereoNote(sr, note, 4096, e, l, r);
            ok = ok && allFinite(l, 1.0f);
        }
    CHECK(ok, "con el warp al máximo la salida es finita");
}

int main()
{
    testBank();
    testSilence();
    testSound();
    testBlockSizes();
    testGlide();
    testEnvelopeAndIdle();
    testLegatoStack();
    testExtremes();
    testAliasing();
    testPhase2();
    testFilters();
    testFilterInEngine();
    testLfo();
    testFx();
    testOtt();
    testSubShapes();
    testSubDry();
    testSubBass();
    testFm();
    testMixVolume();
    testPitchMod();
    testNewFx();
    testLfoAnchor();
    testLfoRetrigSmooth();
    testStereoUnison();
    testWarp();
    if (g_failures == 0)
        std::printf("\nTodas las pruebas pasaron.\n");
    else
        std::printf("\n%d fallos.\n", g_failures);
    return g_failures == 0 ? 0 : 1;
}
