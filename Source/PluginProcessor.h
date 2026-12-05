#pragma once
#include <JuceHeader.h>
#include <array>
#include <vector>
#include <cmath>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

class AeroSphereAIMasterAudioProcessor : public juce::AudioProcessor
{
public:
    AeroSphereAIMasterAudioProcessor();
    ~AeroSphereAIMasterAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}

   #ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
   #endif

    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    void triggerAiListenAndMaster();

    static const juce::StringArray& getOutputFormatList();
    static const juce::StringArray& getAiMasterModelNames();

    float getDetectedRmsDb() const noexcept { return detectedRmsDb.load(); }
    float getDetectedCrestDb() const noexcept { return detectedCrestDb.load(); }
    float getDetectedLeftBiasDb() const noexcept { return detectedLeftBiasDb.load(); }
    int getAiScanCount() const noexcept { return aiScanCount.load(); }

    juce::AudioProcessorValueTreeState apvts;

private:
    static constexpr int maxDelaySamples = 1024;

    struct MasterProfileConfig
    {
        float trimOffsetDb;
        float lowBodyDb;
        float airLiftDb;
        float elevationDeg;
        float budFillPct;
        float leftVocalThickDb;
        float compRatio;
    };

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    MasterProfileConfig getAdaptedMasterProfile(int modelIndex) const;
    float readDelay(std::array<float, maxDelaySamples>& buf, int& pos, float inSample, int delaySamples);
    static float softNoClip(float x, float ceiling);

    std::atomic<float>* aiModelParam = nullptr;
    std::atomic<float>* formatParam = nullptr;
    std::atomic<float>* elevationParam = nullptr;
    std::atomic<float>* budFillParam = nullptr;
    std::atomic<float>* leftThickParam = nullptr;
    std::atomic<float>* masterVolGuardParam = nullptr;

    std::atomic<float> detectedRmsDb { -18.0f };
    std::atomic<float> detectedCrestDb { 10.0f };
    std::atomic<float> detectedLeftBiasDb { 0.0f };
    std::atomic<float> detectedBrightness { 0.2f };
    std::atomic<int> aiScanCount { 0 };

    double sumSqL = 0.0;
    double sumSqR = 0.0;
    double sumDiffSqL = 0.0;
    double sumDiffSqR = 0.0;
    double peakAbs = 1e-6;
    uint64_t sampleCounter = 0;

    double fs = 48000.0;

    float curElevation = 65.0f;
    float curBudFill = 0.90f;
    float curLeftThick = 1.15f;
    float curGainScale = 1.0f;
    float envFollower = 0.0f;

    double lowStateL = 0.0, lowStateR = 0.0;
    double highStateL = 0.0, highStateR = 0.0;
    double leftBodyState = 0.0;

    std::array<float, maxDelaySamples> upBufL{};
    std::array<float, maxDelaySamples> upBufR{};
    std::array<float, maxDelaySamples> budSpreadBufL{};
    std::array<float, maxDelaySamples> budSpreadBufR{};
    int upPosL = 0, upPosR = 0, spreadPosL = 0, spreadPosR = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AeroSphereAIMasterAudioProcessor)
};
