// Pruebas del núcleo DSP (sin JUCE). Se ejecutan con: ctest --output-on-failure
#include "dsp/Engine.h"

#include <cstdio>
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
static double inharmonicDb(double sr, int note, float pos)
{
    constexpr int N = 65536;
    auto p = cleanParams();
    p.oscPos = pos;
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
    for (int f = 0; f < rdw::WavetableBank::kFrames; ++f)
        for (int m = 0; m < rdw::WavetableBank::kMips; ++m)
        {
            const float* t = bank.table(f, m);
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
    ps.subOct = 2;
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
    if (g_failures == 0)
        std::printf("\nTodas las pruebas pasaron.\n");
    else
        std::printf("\n%d fallos.\n", g_failures);
    return g_failures == 0 ? 0 : 1;
}
