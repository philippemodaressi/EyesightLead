# Eyesight Lead '75 – VST3/AU-plugin

Ett gitarrplugin som siktar på leadljudet i Claptons "Eyesight to the Blind" (Tommy, 1975):
en Strat rakt in i bordet: hårt komprimerad, överstyrd till fuzz och komprimerad igen, med lite slapback och plattreverb.

## Signalkedja
1. **Strat-pickup**: fem lägen och en tonratt.
2. **Komp 1 FET** (20:1, snabb) *före* fuzzen. Den matar fuzzen med jämn, hög nivå och ger sustain.
3. **Fuzz / överstyrt bord**: två hårda, asymmetriska klippsteg (upp till 42 dB gain) med mittlyft in och tämjt fräs.
   Med Fuzz på 0 blir det en ren DI. *DI/AMP* kan blanda in en förstärkare med kabinett.
4. **Komp 2 Opto** (10:1) efter fuzzen. Den plattar ut allt till en jämn vägg.
5. **Bords-EQ**, **slapback** och **plattreverb**.

All olinjär bearbetning körs med 4x oversampling.

## Matchat mot originalet
Fuzzens voicing och en 10-bands matchnings-EQ är uppmätta mot ett isolerat leadspår av originalet:
- **Frekvenskurva:** cirka 1–2 dB avvikelse i snitt. Tyngden ligger på 630–1000 Hz och 2,5 kHz, med en dipp vid 1,6 kHz och avrullning över 4 kHz.
- **Övertoner:** asymmetrisk germanium-klippning med starka jämna övertoner och ojämn pulsbredd. Grundtonen är tillbakatryckt, som i originalet.

Matchningen gjordes med en syntetisk testgitarr. Med en riktig Strat kan BAS och MELLAN behöva justeras några steg.

## Bygga
**Enklast:** lägg mappen i ett GitHub-repo. Workflowet i `.github/workflows/build.yml` bygger då
Windows- och Mac-versioner automatiskt. Ladda ner dem under fliken *Actions* → senaste körningen → *Artifacts*.

**Lokalt** (CMake 3.22+ och Visual Studio 2022 / Xcode / g++):
```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```
JUCE hämtas automatiskt. VST3-filen hamnar i `build/EyesightLead_artefacts/Release/VST3/`.
- Windows: kopiera `Eyesight Lead.vst3` till `C:\Program Files\Common Files\VST3\`
- Mac: kopiera till `~/Library/Audio/Plug-Ins/VST3/` (AU: `~/Library/Audio/Plug-Ins/Components/`)

## Användning
- Spela in gitarren **ren och DI** utan ampsim före pluginet. Använd gärna en Strat eller singlecoils.
- Börja med presetet **"Eyesight to the Blind - Lead"**.
- Mittläget eller Mitt+Stall och fingervibrato gör en stor del av ljudet.
- Låter det för platt? Sänk Komp 1. Saknas sustain? Höj Komp 2.

## Testa ljudmotorn utan JUCE
```
cd test && g++ -O2 -std=c++17 -I../Source render_demo.cpp -o render_demo && ./render_demo
```
