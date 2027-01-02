// ColibrinanoLink - reducteurs de bruit (DNR) et notchs automatiques (DNF) portes de SDRLink (C#) : memes algorithmes, memes niveaux 1 a 10.
// Chaque traitement travaille echantillon par echantillon ou par blocs (process accepte n'importe quel n) et annonce son retard theorique.
// DNR : 1 = IA (RNNoise 0.1.1, licence BSD, Jean-Marc Valin / Xiph.Org / Mozilla), 2 = classique (Wiener), 3 = ameliore (MMSE-LSA),
//       4 = IA 2 (RNNoise actuel, grand modele, meme licence ; bibliotheque src\rnnoise\rnnoise2.lib).
// DNF : 1 = d'origine (coupe-bande qui suivent les raies stables), 2 = adaptatif (annulateur de raies NLMS), 3 = spectral (FFT).
// Le type 0 (reglages d'origine de ColibrinanoLink : ALE et AutoNotch) reste dans dsp.cpp et n'a aucun retard ajoute.
#pragma once

struct FxCore {
    virtual ~FxCore() {}
    virtual void setLevel(int l) = 0;                              // 1 a 10
    virtual void reset() = 0;
    virtual void process(const float* x, int n, float* y) = 0;     // echelle +-1, mono
    virtual double delaySamples() const = 0;                       // retard theorique ajoute (en echantillons au debit sr)
};
FxCore* makeDnr(int type, int sr);     // 1 IA, 2 Wiener, 3 MMSE-LSA, 4 IA 2
FxCore* makeDnf(int type, int sr);     // 1 d'origine, 2 adaptatif, 3 spectral
