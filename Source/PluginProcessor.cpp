#include "PluginProcessor.h"
#include "PluginEditor.h"

const juce::StringArray& AeroSphereAIMasterAudioProcessor::getOutputFormatList()
{
    static const juce::StringArray formats {
        "Binaural (2CH)",
        "FOA YouTube (4CH)",
        "SOA ambiX (9CH)",
        "TOA ambiX (16CH)",
        "FOA FuMa (4CH)",
        "SOA FuMa (9CH)",
        "TOA FuMa (16CH)",
        "2.0 Stereo (2CH)",
        "LRCS",
        "Quad",
        "4.0",
        "5.0 Film",
        "5.0 ITU",
        "5.1 Film",
        "5.1 ITU",
        "6.0",
        "6.1",
        "7.0",
        "7.1",
        "7.1 SDDS",
        "5.0.2",
        "5.0.4",
        "5.1.2",
        "5.1.4",
        "7.0.2",
        "7.0.4",
        "7.1.2",
        "7.1.4",
        "9.0.4",
        "9.0.6",
        "9.1.2",
        "9.1.4",
        "9.1.6",
        "8.0",
        "9.1",
        "10.0",
        "11.1",
        "13.1"
    };
    return formats;
}

const juce::StringArray& AeroSphereAIMasterAudioProcessor::getAiMasterModelNames()
{
    static const juce::StringArray models {
        "AI Master 1: Velvet Air Lift",
        "AI Master 2: 7.1 SDDS Buds Fill",
        "AI Master 3: Left Vocal Body + Up",
        "AI Master 4: Clean Unity (Zero Jump)",
        "AI Master 5: Deep Sky Sphere"
    };
    return models;
}

AeroSphereAIMasterAudioProcessor::AeroSphereAIMasterAudioProcessor()
    : AudioProcessor(BusesProperties()
                     .withInput("Input", juce::AudioChannelSet::stereo(), true)
                     .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "AI_MASTER_STATE", createParameterLayout())
{
    aiModelParam = apvts.getRawParameterValue("ai_model");
    formatParam = apvts.getRawParameterValue("out_format");
    elevationParam = apvts.getRawParameterValue("up_lift");
    budFillParam = apvts.getRawParameterValue("bud_fill");
    leftThickParam = apvts.getRawParameterValue("left_vocal_thick");
    masterVolGuardParam = apvts.getRawParameterValue("vol_trim_db");
}

juce::AudioProcessorValueTreeState::ParameterLayout AeroSphereAIMasterAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "ai_model", 1 }, "AI Master Model", getAiMasterModelNames(), 1));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "out_format", 1 }, "Output Format", getOutputFormatList(), 19));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "up_lift", 1 }, "Audio Up Lift",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 70.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "bud_fill", 1 }, "2-Buds Full Fill",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 95.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "left_vocal_thick", 1 }, "Left Vocal Body",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 55.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "vol_trim_db", 1 }, "Safe Level Trim",
        juce::NormalisableRange<float>(-12.0f, 0.5f, 0.05f), 0.0f));

    return { params.begin(), params.end() };
}

void AeroSphereAIMasterAudioProcessor::prepareToPlay(double sampleRate, int)
{
    fs = (sampleRate > 1000.0) ? sampleRate : 48000.0;

    sumSqL = sumSqR = sumDiffSqL = sumDiffSqR = 0.0;
    peakAbs = 1e-6;
    sampleCounter = 0;

    lowStateL = lowStateR = highStateL = highStateR = leftBodyState = 0.0;
    upPosL = upPosR = spreadPosL = spreadPosR = 0;

    std::fill(upBufL.begin(), upBufL.end(), 0.0f);
    std::fill(upBufR.begin(), upBufR.end(), 0.0f);
    std::fill(budSpreadBufL.begin(), budSpreadBufL.end(), 0.0f);
    std::fill(budSpreadBufR.begin(), budSpreadBufR.end(), 0.0f);

    curElevation = (elevationParam != nullptr) ? elevationParam->load() : 70.0f;
    curBudFill = ((budFillParam != nullptr) ? budFillParam->load() : 95.0f) * 0.01f;
    curLeftThick = 1.0f + ((leftThickParam != nullptr) ? leftThickParam->load() : 55.0f) * 0.01f;
    curGainScale = 1.0f;
    envFollower = 0.0f;
}

bool AeroSphereAIMasterAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto& mainIn = layouts.getMainInputChannelSet();
    const auto& mainOut = layouts.getMainOutputChannelSet();

    if (mainIn != mainOut)
        return false;

    return mainOut == juce::AudioChannelSet::stereo()
        || mainOut == juce::AudioChannelSet::mono();
}

void AeroSphereAIMasterAudioProcessor::triggerAiListenAndMaster()
{
    if (sampleCounter > 0)
    {
        const double invN = 1.0 / static_cast<double>(sampleCounter);
        const double rms = std::sqrt(0.5 * (sumSqL + sumSqR) * invN + 1e-12);
        const double rmsDb = 20.0 * std::log10(rms);
        const double crestDb = 20.0 * std::log10(std::max(peakAbs, 1e-12) / rms);

        const double lPow = sumSqL * invN + 1e-12;
        const double rPow = sumSqR * invN + 1e-12;
        const double lrBiasDb = 10.0 * std::log10(lPow / rPow);

        const double hfRatio = (sumDiffSqL + sumDiffSqR) / (sumSqL + sumSqR + 1e-12);

        detectedRmsDb.store(static_cast<float>(rmsDb));
        detectedCrestDb.store(static_cast<float>(crestDb));
        detectedLeftBiasDb.store(static_cast<float>(lrBiasDb));
        detectedBrightness.store(static_cast<float>(hfRatio));
    }
    aiScanCount.fetch_add(1);
}

AeroSphereAIMasterAudioProcessor::MasterProfileConfig AeroSphereAIMasterAudioProcessor::getAdaptedMasterProfile(int modelIndex) const
{
    const float rmsDb = detectedRmsDb.load();
    const float bright = detectedBrightness.load();
    const float leftBias = detectedLeftBiasDb.load();
    const int fmtIdx = (formatParam != nullptr) ? static_cast<int>(formatParam->load()) : 19;

    const bool isSurroundOrHeight = (fmtIdx >= 8);
    const float formatLiftBoost = isSurroundOrHeight ? 12.0f : 0.0f;
    const float formatBudBoost = isSurroundOrHeight ? 10.0f : 0.0f;

    float safeTrim = 0.0f;
    if (rmsDb > -11.0f)
        safeTrim = -1.8f;
    else if (rmsDb > -14.0f)
        safeTrim = -0.8f;

    float airTrim = (bright > 0.25f) ? -0.6f : 0.2f;
    float leftBodyTrim = (leftBias > 1.0f) ? -0.4f : 0.3f;

    switch (modelIndex)
    {
        case 0:
            return { safeTrim - 0.2f, -0.4f, 1.3f + airTrim, 66.0f + formatLiftBoost, 86.0f + formatBudBoost, 1.3f + leftBodyTrim, 1.8f };
        case 1:
            return { safeTrim - 0.1f, 0.3f, 1.0f + airTrim, 74.0f + formatLiftBoost, 100.0f, 1.6f + leftBodyTrim, 2.0f };
        case 2:
            return { safeTrim - 0.3f, -0.2f, 1.1f + airTrim, 78.0f + formatLiftBoost, 92.0f + formatBudBoost, 2.2f + leftBodyTrim, 1.7f };
        case 3:
            return { safeTrim, 0.0f, 0.6f + airTrim, 54.0f + formatLiftBoost, 82.0f + formatBudBoost, 1.1f + leftBodyTrim, 1.5f };
        case 4:
        default:
            return { safeTrim - 0.2f, 0.1f, 1.2f + airTrim, 84.0f + formatLiftBoost, 98.0f + formatBudBoost, 1.5f + leftBodyTrim, 2.1f };
    }
}

float AeroSphereAIMasterAudioProcessor::readDelay(std::array<float, maxDelaySamples>& buf, int& pos, float inSample, int delaySamples)
{
    const int d = juce::jlimit(1, maxDelaySamples - 2, delaySamples);
    buf[pos] = inSample;
    int readIdx = pos - d;
    if (readIdx < 0)
        readIdx += maxDelaySamples;
    const float out = buf[readIdx];
    pos = (pos + 1) % maxDelaySamples;
    return out;
}

float AeroSphereAIMasterAudioProcessor::softNoClip(float x, float ceiling)
{
    const float knee = ceiling * 0.84f;
    if (std::abs(x) <= knee)
        return x;
    return ceiling * std::tanh(x / ceiling);
}

void AeroSphereAIMasterAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int totalIn = getTotalNumInputChannels();
    const int totalOut = getTotalNumOutputChannels();
    const int numSamples = buffer.getNumSamples();

    for (int i = totalIn; i < totalOut; ++i)
        buffer.clear(i, 0, numSamples);

    if (numSamples == 0 || totalOut == 0)
        return;

    float* outL = buffer.getWritePointer(0);
    float* outR = (totalOut > 1) ? buffer.getWritePointer(1) : nullptr;
    const float* inRPtr = (totalIn > 1) ? buffer.getReadPointer(1) : outL;

    for (int i = 0; i < numSamples; ++i)
    {
        const double sL = static_cast<double>(outL[i]);
        const double sR = static_cast<double>(inRPtr[i]);

        sumSqL += sL * sL;
        sumSqR += sR * sR;
        peakAbs = std::max(peakAbs, std::max(std::abs(sL), std::abs(sR)));

        if (i > 0)
        {
            const double dL = sL - static_cast<double>(outL[i - 1]);
            const double dR = sR - static_cast<double>(inRPtr[i - 1]);
            sumDiffSqL += dL * dL;
            sumDiffSqR += dR * dR;
        }
        ++sampleCounter;
    }

    if ((sampleCounter % static_cast<uint64_t>(fs * 0.5)) < static_cast<uint64_t>(numSamples))
    {
        const double invN = 1.0 / static_cast<double>(sampleCounter);
        const double rms = std::sqrt(0.5 * (sumSqL + sumSqR) * invN + 1e-12);
        const double rmsDb = 20.0 * std::log10(rms);
        const double crestDb = 20.0 * std::log10(std::max(peakAbs, 1e-12) / rms);
        const double lrBiasDb = 10.0 * std::log10((sumSqL * invN + 1e-12) / (sumSqR * invN + 1e-12));
        const double hfRatio = (sumDiffSqL + sumDiffSqR) / (sumSqL + sumSqR + 1e-12);

        detectedRmsDb.store(static_cast<float>(rmsDb));
        detectedCrestDb.store(static_cast<float>(crestDb));
        detectedLeftBiasDb.store(static_cast<float>(lrBiasDb));
        detectedBrightness.store(static_cast<float>(hfRatio));
    }

    const int modelIdx = (aiModelParam != nullptr) ? static_cast<int>(aiModelParam->load()) : 1;
    const MasterProfileConfig aiCfg = getAdaptedMasterProfile(modelIdx);

    const float userUp = (elevationParam != nullptr) ? elevationParam->load() : 70.0f;
    const float userBud = ((budFillParam != nullptr) ? budFillParam->load() : 95.0f) * 0.01f;
    const float userLeftThick = ((leftThickParam != nullptr) ? leftThickParam->load() : 55.0f) * 0.01f;
    const float userTrimDb = (masterVolGuardParam != nullptr) ? masterVolGuardParam->load() : 0.0f;

    const float targetElevNorm = juce::jlimit(0.0f, 1.0f, (0.5f * aiCfg.elevationDeg + 0.5f * userUp) / 100.0f);
    const float targetBudFill = juce::jlimit(0.0f, 1.0f, 0.5f * (aiCfg.budFillPct * 0.01f) + 0.5f * userBud);
    const float targetLeftThickGain = juce::Decibels::decibelsToGain(
        juce::jlimit(0.0f, 3.0f, aiCfg.leftVocalThickDb * (0.4f + 0.8f * userLeftThick)));

    const float combinedDb = juce::jlimit(-18.0f, 0.5f, aiCfg.trimOffsetDb + userTrimDb);
    const float targetMasterGain = juce::Decibels::decibelsToGain(combinedDb);

    const float lowCoeff = static_cast<float>(1.0 - std::exp(-2.0 * M_PI * 220.0 / fs));
    const float highCoeff = static_cast<float>(1.0 - std::exp(-2.0 * M_PI * 4500.0 / fs));
    const float bodyCoeff = static_cast<float>(1.0 - std::exp(-2.0 * M_PI * 360.0 / fs));

    const float lowGain = juce::Decibels::decibelsToGain(aiCfg.lowBodyDb) * (1.0f - 0.15f * targetElevNorm);
    const float airGain = juce::Decibels::decibelsToGain(aiCfg.airLiftDb) * (1.0f + 0.22f * targetElevNorm);

    const int upDelaySamples = static_cast<int>(0.0022 * fs);
    const int budDelaySamples = static_cast<int>(0.0045 * fs);

    for (int i = 0; i < numSamples; ++i)
    {
        curElevation += 0.02f * (targetElevNorm - curElevation);
        curBudFill += 0.02f * (targetBudFill - curBudFill);
        curLeftThick += 0.02f * (targetLeftThickGain - curLeftThick);
        curGainScale += 0.02f * (targetMasterGain - curGainScale);

        float xL = outL[i];
        float xR = inRPtr[i];

        leftBodyState += bodyCoeff * (static_cast<double>(xL) - leftBodyState);
        const float leftThickened = xL + static_cast<float>(leftBodyState) * (curLeftThick - 1.0f) * 0.45f;

        const float spreadL = readDelay(budSpreadBufL, spreadPosL, leftThickened, budDelaySamples);
        const float spreadR = readDelay(budSpreadBufR, spreadPosR, xR, budDelaySamples + 17);

        float fillL = leftThickened * (1.0f - 0.22f * curBudFill) + spreadR * (0.34f * curBudFill);
        float fillR = xR * (1.0f - 0.22f * curBudFill) + spreadL * (0.34f * curBudFill);

        lowStateL += lowCoeff * (static_cast<double>(fillL) - lowStateL);
        lowStateR += lowCoeff * (static_cast<double>(fillR) - lowStateR);

        highStateL += highCoeff * (static_cast<double>(fillL) - highStateL);
        highStateR += highCoeff * (static_cast<double>(fillR) - highStateR);

        const float midL = static_cast<float>((highStateL - lowStateL));
        const float midR = static_cast<float>((highStateR - lowStateR));
        const float airL = fillL - static_cast<float>(highStateL);
        const float airR = fillR - static_cast<float>(highStateR);

        const float shapedL = static_cast<float>(lowStateL) * lowGain + midL + airL * airGain;
        const float shapedR = static_cast<float>(lowStateR) * lowGain + midR + airR * airGain;

        const float upL = readDelay(upBufL, upPosL, shapedL, upDelaySamples);
        const float upR = readDelay(upBufR, upPosR, shapedR, upDelaySamples + 11);

        const float upMix = 0.42f * curElevation;
        float finalL = (shapedL * (1.0f - 0.25f * upMix) + upL * upMix) * curGainScale;
        float finalR = (shapedR * (1.0f - 0.25f * upMix) + upR * upMix) * curGainScale;

        const float peakSample = std::max(std::abs(finalL), std::abs(finalR));
        const float coeff = (peakSample > envFollower) ? 0.05f : 0.002f;
        envFollower += coeff * (peakSample - envFollower);

        float guard = 1.0f;
        if (envFollower > 0.88f)
            guard = 0.88f / envFollower;

        outL[i] = softNoClip(finalL * guard, 0.96f);
        if (outR != nullptr)
            outR[i] = softNoClip(finalR * guard, 0.96f);
    }
}

juce::AudioProcessorEditor* AeroSphereAIMasterAudioProcessor::createEditor()
{
    return new AeroSphereAIMasterAudioProcessorEditor(*this);
}

void AeroSphereAIMasterAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void AeroSphereAIMasterAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState(getXmlFromBinary(data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName(apvts.state.getType()))
        apvts.replaceState(juce::ValueTree::fromXml(*xmlState));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AeroSphereAIMasterAudioProcessor();
}
