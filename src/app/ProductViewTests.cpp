#include "RecoveredProductView.h"
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <stdexcept>

int main (int argc, char** argv)
{
    if (argc != 5)
    {
        std::cerr << "Expected model-directory asset-directory default-preset output-directory" << std::endl;
        return 2;
    }
    try
    {
        juce::ScopedJuceInitialiser_GUI initialiser;
        reloaded::app::useBrazilianPortuguese();
        const auto cwd = juce::File::getCurrentWorkingDirectory();
        const auto models = cwd.getChildFile (argv[1]);
        const auto assets = cwd.getChildFile (argv[2]);
        const auto preset = cwd.getChildFile (argv[3]);
        const auto output = cwd.getChildFile (argv[4]);
        output.createDirectory();
        auto require = [] (bool pass, const juce::String& message)
        { if (! pass) throw std::runtime_error (message.toStdString()); };
        auto png = [&] (const juce::Image& image, const juce::String& name)
        {
            const auto stream = output.getChildFile (name + ".png").createOutputStream();
            require (stream != nullptr, "Cannot create snapshot " + name);
            stream->setPosition (0);
            require (stream->truncate().wasOk() && juce::PNGImageFormat().writeImageToStream (image, *stream), "Cannot write snapshot " + name);
        };
        auto changedPixels = [] (const juce::Image& a, const juce::Image& b, juce::Rectangle<int> bounds)
        {
            int count = 0;
            for (int y = bounds.getY(); y < bounds.getBottom(); ++y)
                for (int x = bounds.getX(); x < bounds.getRight(); ++x)
                    if (a.getPixelAt (x, y) != b.getPixelAt (x, y)) ++count;
            return count;
        };
        reloaded::contracts::ParameterCatalog catalog;
        require (catalog.load (models).wasOk(), "Cannot load recovered catalog");
        reloaded::contracts::PresetDocument document;
        require (document.load (preset).wasOk(), "Cannot load Default preset");
        reloaded::app::RecoveredProductView view (catalog, document, models, assets);
        require (view.loadSection ("pedals").wasOk(), view.missingResources().joinIntoString (", "));
        require (view.recoveredControlCount() == 25, "Pedal layout control coverage mismatch");
        const auto pedalControlCount = view.recoveredControlCount();
        auto findWidget = [&] (const juce::String& name) -> juce::Component*
        {
            if (auto* canvas = view.getChildComponent (0))
                for (auto* child : canvas->getChildren()) if (child->getName() == name) return child;
            return nullptr;
        };
        auto image = view.renderSnapshot();
        require (image.isValid() && image.getWidth() == 1024 && image.getHeight() == 750, "Original-coordinate render failed");
        png (image, "pedals-default");
        document.setValue ("/parameters/pedalParameters/compressor:compressorCompression", 0.0);
        view.refreshFromDocument();
        auto low = view.renderSnapshot();
        document.setValue ("/parameters/pedalParameters/compressor:compressorCompression", 1.0);
        view.refreshFromDocument();
        auto high = view.renderSnapshot();
        const auto* compressorDial = findWidget ("compCompressionKnob");
        require (compressorDial != nullptr && compressorDial->isVisible(), "Compressor dial is missing");
        const auto knobPixels = changedPixels (low, high, compressorDial->getBounds());
        const auto allPixels = changedPixels (low, high, { 0, 0, 1024, 750 });
        png (low, "pedals-compression-zero");
        png (high, "pedals-compression-one");
        require (knobPixels > 64 && knobPixels == allPixels, "Compressor dial changed " + juce::String (knobPixels)
                 + " of " + juce::String (allPixels) + " pixels inside " + compressorDial->getBounds().toString());
        document.setValue ("/parameters/pedalParameters/compressor:compressorActive", false);
        view.refreshFromDocument();
        auto off = view.renderSnapshot();
        document.setValue ("/parameters/pedalParameters/compressor:compressorActive", true);
        view.refreshFromDocument();
        auto on = view.renderSnapshot();
        const auto* compressorLamp = findWidget ("compLED");
        const auto* compressorSwitch = findWidget ("compActiveSwitch");
        require (compressorLamp != nullptr && compressorSwitch != nullptr && compressorLamp->isVisible()
                 && compressorSwitch->isVisible(), "Compressor switch or lamp is missing");
        const auto ledPixels = changedPixels (off, on, compressorLamp->getBounds());
        const auto switchPixels = changedPixels (off, on, compressorSwitch->getBounds());
        require (ledPixels > 50 && switchPixels > 50
                 && ledPixels + switchPixels == changedPixels (off, on, { 0, 0, 1024, 750 }),
                 "Compressor switch changed pixels outside the lamp and footswitch");
        png (on, "pedals-compressor-active");
        std::array<juce::Image, 3> modes;
        for (int i = 0; i < 3; ++i)
        {
            document.setValue ("/parameters/pedalParameters/mod:modMode", i);
            view.refreshFromDocument();
            modes[static_cast<std::size_t> (i)] = view.renderSnapshot();
            png (modes[static_cast<std::size_t> (i)], "pedals-mod-mode-" + juce::String (i));
        }
        const juce::StringArray modeNames { "modTremoloModeButton", "modChorusModeButton", "modVibratoModeButton" };
        for (int i = 0; i < modeNames.size(); ++i)
        {
            const auto* radio = findWidget (modeNames[i]);
            require (radio != nullptr && radio->isVisible(), "Reloaded MOD mode option is missing");
            require (changedPixels (modes[std::size_t (i)], modes[std::size_t ((i + 1) % modeNames.size())], radio->getBounds()) > 50,
                     "MOD selection did not render in its labelled option: " + modeNames[i]);
        }
        {
            // Public Reset-menu observations: Speed -> 3.92 Hz, Intensity -> 50%.
            // This does not qualify native double-click recognition or drag laws.
            const juce::String speedPath = "/parameters/pedalParameters/mod:modSpeed";
            const juce::String intensityPath = "/parameters/pedalParameters/mod:modIntensity";
            const auto saved = document.toBytes();
            auto* speed = findWidget ("modSpeedKnob");
            require (speed != nullptr, "MOD reset control missing");
            int contexts = 0, edits = 0;
            juce::String contextPath;
            juce::Component* contextSource = nullptr;
            view.onParameterContext = [&] (const auto& path, auto& source)
            { ++contexts; contextPath = path; contextSource = &source; };
            view.onParameterEdited = [&] (const auto&) { ++edits; };
            require (speed->keyPressed (juce::KeyPress (juce::KeyPress::F10Key, juce::ModifierKeys::shiftModifier, 0))
                         && contexts == 1 && contextPath == speedPath && contextSource == speed
                         && document.toBytes() == saved,
                     "Context request did not reach its bound parameter without editing");
            document.setValue (speedPath, 4.44);
            document.setValue (intensityPath, 0.58);
            view.refreshFromDocument();
            require (view.canResetParameter (speedPath) && view.resetParameterToDefault (speedPath)
                         && document.getValue (speedPath).toString() == "3.92"
                         && document.getValue (intensityPath).toString().getDoubleValue() == 0.58 && edits == 1,
                     "Speed Reset did not restore only the declared default");
            require (view.resetParameterToDefault (intensityPath)
                         && document.getValue (intensityPath).toString() == "0.5" && edits == 2,
                     "Intensity Reset did not restore the declared default");
            const auto beforeRejection = document.toBytes();
            speed->setEnabled (false);
            require (! view.canResetParameter (speedPath) && ! view.resetParameterToDefault (speedPath)
                         && ! view.resetParameterToDefault ("/parameters/pedalParameters/mod:modulationMeter")
                         && ! view.resetParameterToDefault ("/missing:parameter")
                         && document.toBytes() == beforeRejection && edits == 2,
                     "Reset bypassed disabled, read-only or unknown parameter guards");
            speed->setEnabled (true);
            require (document.loadData (saved.getData(), saved.getSize()).wasOk(), "Cannot restore reset-test fixture");
            view.onParameterContext = {};
            view.onParameterEdited = {};
            view.refreshFromDocument();
            require (document.toBytes() == saved, "Reset checks changed the saved preset bytes");
        }
        {
            // Observed on the existing Asato MOD controls: arrows add 0.01
            // to the current value, including its fractional preset residue;
            // Shift keeps that interval. This is UI behavior, not DSP parity.
            const juce::String speedPath = "/parameters/pedalParameters/mod:modSpeed";
            const juce::String intensityPath = "/parameters/pedalParameters/mod:modIntensity";
            auto* speed = findWidget ("modSpeedKnob");
            auto* intensity = findWidget ("modIntensityKnob");
            require (speed != nullptr && intensity != nullptr, "MOD keyboard controls missing");
            const auto savedSpeed = document.getValue (speedPath);
            const auto savedIntensity = document.getValue (intensityPath);
            const auto savedDocument = document.toBytes();
            document.setValue (speedPath, 0.69);
            document.setValue (intensityPath, 0.611526);
            view.refreshFromDocument();
            auto expectKey = [&] (juce::Component* widget, int code, juce::ModifierKeys mods,
                                 const juce::String& path, double expected)
            {
                require (widget->keyPressed (juce::KeyPress (code, mods, 0)), "MOD arrow key was not handled");
                const auto actual = document.getValue (path).toString().getDoubleValue();
                require (std::abs (actual - expected) < 1.e-12,
                         "MOD keyboard step lost its preset residue: " + path + " got " + juce::String (actual, 8));
            };
            expectKey (intensity, juce::KeyPress::upKey, {}, intensityPath, 0.621526);
            expectKey (intensity, juce::KeyPress::downKey, juce::ModifierKeys::shiftModifier, intensityPath, 0.611526);
            expectKey (intensity, juce::KeyPress::upKey, juce::ModifierKeys::shiftModifier, intensityPath, 0.621526);
            expectKey (intensity, juce::KeyPress::downKey, {}, intensityPath, 0.611526);
            expectKey (speed, juce::KeyPress::upKey, {}, speedPath, 0.70);
            expectKey (speed, juce::KeyPress::upKey, juce::ModifierKeys::shiftModifier, speedPath, 0.71);
            expectKey (speed, juce::KeyPress::downKey, juce::ModifierKeys::shiftModifier, speedPath, 0.70);
            expectKey (speed, juce::KeyPress::downKey, {}, speedPath, 0.69);
            auto speedAX = speed->createAccessibilityHandler();
            auto* speedValue = speedAX->getValueInterface();
            require (speedValue != nullptr, "Interactive MOD speed value missing");
            const auto beforeRateDisplay = document.toBytes();
            require (speedValue->getCurrentValueAsString() == "0.69 Hz" && document.toBytes() == beforeRateDisplay,
                     "MOD speed readback exposes a floating-point tail or edits its value");
            document.setValue (speedPath, 1.2345678);
            view.refreshFromDocument();
            const auto preciseRateDocument = document.toBytes();
            require (speedValue->getCurrentValueAsString() == "1.23 Hz" && speedValue->getCurrentValue() == 1.2345678
                         && document.toBytes() == preciseRateDocument,
                     "MOD rate readout must round to two places and preserve the stored value");
            document.setValue (speedPath, 3.40020320057869);
            view.refreshFromDocument();
            require (speedValue->getCurrentValueAsString() == "3.40 Hz" && speedValue->getCurrentValue() == 3.40020320057869,
                     "Native MOD drag readout does not match the archived text and stored value");
            for (const auto* text : { "3.92 Hz", "7.19 Hz" })
            {
                speedValue->setValueAsString (text);
                require (speedValue->getCurrentValueAsString() == text, "MOD speed did not round-trip Hz");
            }
            speedValue->setValueAsString ("3,40 Hz");
            require (speedValue->getCurrentValue() == 3.4 && speedValue->getCurrentValueAsString() == "3.40 Hz",
                     "MOD speed did not preserve the measured unit and trailing zero");
            const auto beforeWrongUnit = document.toBytes();
            speedValue->setValueAsString ("3.92 ms");
            require (document.toBytes() == beforeWrongUnit, "MOD speed accepted an unrelated unit");
            auto intensityAX = intensity->createAccessibilityHandler();
            auto* intensityValue = intensityAX->getValueInterface();
            require (intensityValue != nullptr, "Interactive MOD intensity value missing");
            for (const int percent : { 0, 50, 100 })
            {
                const auto text = juce::String (percent) + " %";
                intensityValue->setValueAsString (text);
                require (intensityValue->getCurrentValue() == percent / 100.0
                             && intensityValue->getCurrentValueAsString() == text,
                         "MOD intensity did not round-trip its percentage readout");
            }
            document.setValue (intensityPath, 0.611526);
            view.refreshFromDocument();
            // Retain the adapter's Left/Right aliases and do not consume
            // application/system shortcuts while admitting Shift arrows.
            expectKey (intensity, juce::KeyPress::rightKey, {}, intensityPath, 0.621526);
            expectKey (intensity, juce::KeyPress::leftKey, juce::ModifierKeys::shiftModifier, intensityPath, 0.611526);
            const auto beforeShortcut = document.toBytes();
            for (const auto flags : { juce::ModifierKeys::ctrlModifier, juce::ModifierKeys::altModifier,
                                      juce::ModifierKeys::commandModifier })
                require (! intensity->keyPressed (juce::KeyPress (juce::KeyPress::upKey, flags, 0))
                             && document.toBytes() == beforeShortcut, "MOD captured an application/system shortcut");
            document.setValue (speedPath, savedSpeed);
            document.setValue (intensityPath, savedIntensity);
            view.refreshFromDocument();
            require (document.toBytes() == savedDocument, "MOD keyboard test did not restore its preset");
        }
        {
            // Horizontal motion during a vertical fine drag must preserve the preset.
            const juce::String path = "/parameters/pedalParameters/mod:modIntensity";
            auto* intensity = findWidget ("modIntensityKnob");
            require (intensity != nullptr, "MOD intensity control missing");
            const auto saved = document.toBytes();
            require (document.setValue (path, "0.6115260").wasOk(), "Cannot prepare fractional intensity");
            view.refreshFromDocument();
            const auto before = document.toBytes();
            juce::StringArray edited;
            view.onParameterEdited = [&] (const auto& changedPath) { edited.add (changedPath); };
            const juce::Point<float> start { 28.f, 28.f };
            const auto event = [&] (juce::Point<float> offset, bool held)
            {
                const auto now = juce::Time::getCurrentTime();
                const auto flags = juce::ModifierKeys::shiftModifier
                    | (held ? juce::ModifierKeys::leftButtonModifier : 0);
                return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), start + offset,
                    juce::ModifierKeys (flags), 0.f, 0.f, 0.f, 0.f, 0.f, intensity, intensity,
                    now, start, now, 1, ! offset.isOrigin());
            };
            intensity->mouseDown (event ({}, true));
            intensity->mouseDrag (event ({ 20.f, 0.f }, true));
            require (edited.isEmpty() && document.toBytes() == before, "Horizontal fine drag rounded the preset");
            intensity->mouseDrag (event ({ 20.f, -20.f }, true));
            require (document.getValue (path).toString().getDoubleValue() == 0.62
                     && edited == juce::StringArray { path }, "Vertical fine drag did not publish the new value");
            intensity->mouseDrag (event ({ 20.f, 0.f }, true));
            intensity->mouseDrag (event ({ 18.f, 0.f }, true));
            intensity->mouseUp (event ({ 18.f, 0.f }, false));
            require (document.toBytes() == before && edited == juce::StringArray { path, path },
                     "Returning to the initial vertical position did not restore the stored value");

            intensity->mouseDown (event ({}, true));
            require (document.setValue (path, "0.7123456").wasOk(), "Cannot apply a concurrent model edit");
            const auto externalEdit = document.toBytes();
            intensity->mouseDrag (event ({ 20.f, 0.f }, true));
            intensity->mouseUp (event ({ 20.f, 0.f }, false));
            require (document.toBytes() == externalEdit && edited == juce::StringArray { path, path },
                     "Horizontal fine drag overwrote a concurrent model edit");
            require (document.loadData (saved.getData(), saved.getSize()).wasOk(), "Cannot restore drag fixture");
            view.onParameterEdited = {};
            view.refreshFromDocument();
        }
       #if JUCE_MAC
        {
            const juce::String path = "/parameters/pedalParameters/compressor:compressorCompression";
            auto* knob = findWidget ("compCompressionKnob");
            require (knob != nullptr, "Compression knob missing");
            const auto saved = document.toBytes();
            require (document.setValue (path, "0.5").wasOk(), "Cannot prepare the Option drag");
            view.refreshFromDocument();
            const auto original = document.toBytes();
            const juce::Point<float> start { 28.f, 28.f };
            const auto event = [&] (juce::Point<float> offset, bool held, bool option)
            {
                const auto now = juce::Time::getCurrentTime();
                const auto flags = (option ? juce::ModifierKeys::altModifier : 0)
                    | (held ? juce::ModifierKeys::leftButtonModifier : 0);
                return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), start + offset,
                    juce::ModifierKeys (flags), 0.f, 0.f, 0.f, 0.f, 0.f, knob, knob,
                    now, start, now, 1, ! offset.isOrigin());
            };
            const auto number = [&] { return document.getValue (path).toString().getDoubleValue(); };
            knob->mouseDown (event ({}, true, true));
            knob->mouseDrag (event ({ 6.f, 0.f }, true, true));
            require (document.toBytes() == original, "Horizontal Option drag edited the preset");
            knob->mouseDrag (event ({ 6.f, -8.f }, true, true));
            require (std::abs (number() - 0.505) < 1.e-12, "Option drag lost its fine increment");
            const auto fine = document.toBytes();
            knob->mouseDrag (event ({ 6.f, -8.f }, true, false));
            require (document.toBytes() == fine, "Releasing Option made a stationary rotary control jump");
            knob->mouseUp (event ({ 6.f, -8.f }, false, false));

            require (document.loadData (original.getData(), original.getSize()).wasOk(), "Cannot re-seed the Option drag");
            view.refreshFromDocument();
            knob->mouseDown (event ({}, true, false));
            knob->mouseDrag (event ({ 0.f, -24.f }, true, false));
            require (std::abs (number() - 0.6) < 1.e-12, "Normal rotary travel changed");
            const auto coarse = document.toBytes();
            knob->mouseDrag (event ({ 0.f, -24.f }, true, true));
            require (document.toBytes() == coarse, "Pressing Option made a stationary rotary control jump");
            knob->mouseDrag (event ({ 0.f, -32.f }, true, true));
            require (std::abs (number() - 0.605) < 1.e-12, "Option drag did not continue from the coarse value");
            knob->mouseDrag (event ({ 0.f, -24.f }, true, true));
            knob->mouseUp (event ({ 0.f, -24.f }, false, true));
            require (document.toBytes() == coarse, "Returning to the fine-drag anchor changed the stored value");
            require (document.loadData (saved.getData(), saved.getSize()).wasOk(), "Cannot restore the Option-drag fixture");
            view.refreshFromDocument();
        }
       #endif
        {
            // Paired native MOD observations distinguish fractional wheel motion
            // from keyboard increments. Exact doubles below test the OWN mapping;
            // the native AX observation has only seven fractional digits.
            const juce::String speedPath = "/parameters/pedalParameters/mod:modSpeed";
            const juce::String intensityPath = "/parameters/pedalParameters/mod:modIntensity";
            const juce::String modePath = "/parameters/pedalParameters/mod:modMode";
            auto* speed = findWidget ("modSpeedKnob");
            auto* intensity = findWidget ("modIntensityKnob");
            auto* mode = findWidget ("modModeSwitch");
            require (speed != nullptr && intensity != nullptr && mode != nullptr, "MOD wheel controls missing");
            const auto savedSpeed = document.getValue (speedPath);
            const auto savedIntensity = document.getValue (intensityPath);
            const auto savedMode = document.getValue (modePath);
            const auto savedDocument = document.toBytes();
            auto wheel = [] (juce::Component* widget, float deltaY, float deltaX = 0.0f)
            {
                const auto now = juce::Time::getCurrentTime();
                const juce::MouseEvent event (juce::Desktop::getInstance().getMainMouseSource(), { 10.0f, 10.0f }, {},
                                             0.0f, 0.0f, 0.0f, 0.0f, 0.0f, widget, widget, now, { 10.0f, 10.0f }, now, 0, false);
                const juce::MouseWheelDetails details { deltaX, deltaY, false, true, false };
                widget->mouseWheelMove (event, details);
            };
            auto expectValue = [&] (const juce::String& path, double expected)
            {
                require (std::abs (document.getValue (path).toString().getDoubleValue() - expected) < 1.e-12,
                         "MOD wheel magnitude/residue mismatch: " + path);
            };
            struct WheelCase { juce::Component* widget; juce::String path; double initial; float delta; double expected; };
            for (const auto& item : { WheelCase { intensity, intensityPath, 0.611526, 1.0f / 512.0f, 0.61181896875 },
                                      WheelCase { intensity, intensityPath, 0.611526, 5.0f / 256.0f, 0.6144556875 },
                                      WheelCase { speed, speedPath, 0.69, 1.0f / 512.0f, 0.691904296875 },
                                      WheelCase { speed, speedPath, 0.69, 5.0f / 256.0f, 0.70904296875 } })
            {
                document.setValue (item.path, item.initial);
                view.refreshFromDocument();
                wheel (item.widget, item.delta);
                expectValue (item.path, item.expected);
                wheel (item.widget, -item.delta);
                expectValue (item.path, item.initial);
            }
            const auto beforeIgnored = document.toBytes();
            for (const auto delta : { 0.0f, std::numeric_limits<float>::infinity(),
                                      -std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN() })
                wheel (intensity, delta);
            wheel (intensity, 0.0f, 0.1f);
            require (! intensity->keyPressed (juce::KeyPress (juce::KeyPress::pageUpKey))
                         && ! intensity->keyPressed (juce::KeyPress (juce::KeyPress::pageDownKey))
                         && document.toBytes() == beforeIgnored, "Ignored wheel/Page input edited the MOD state");
            // These bounds and selector cases retain OWN policies; no native
            // selector or out-of-range wheel equivalence is asserted here.
            wheel (speed, 1000.0f);
            expectValue (speedPath, 7.19);
            wheel (speed, -1000.0f);
            expectValue (speedPath, 0.69);
            document.setValue (modePath, 1);
            view.refreshFromDocument();
            wheel (mode, 1.0f / 512.0f);
            expectValue (modePath, 2.0);
            wheel (mode, -5.0f / 256.0f);
            expectValue (modePath, 1.0);
            document.setValue (speedPath, savedSpeed);
            document.setValue (intensityPath, savedIntensity);
            document.setValue (modePath, savedMode);
            view.refreshFromDocument();
            require (document.toBytes() == savedDocument, "MOD wheel test did not restore its preset");
        }
        {
            // Public post-reset drag snapshots. The reference uses y-up content
            // points, while JUCE delivers y-down points local to the control.
            const juce::String speedPath = "/parameters/pedalParameters/mod:modSpeed";
            const juce::String intensityPath = "/parameters/pedalParameters/mod:modIntensity";
            auto* speed = findWidget ("modSpeedKnob");
            auto* intensity = findWidget ("modIntensityKnob");
            require (speed != nullptr && intensity != nullptr, "MOD drag controls missing");
            const auto saved = document.toBytes();
            struct DragCase
            {
                int snapshot;
                bool speed;
                juce::Point<float> displacement;
                std::uint64_t expected;
            };
            const DragCase cases[] {
                { 3,  true,  { 0.f, -19.9921875f },   0x3fdaaf6140000000ULL },
                { 5,  true,  { 0.f,  19.99609375f },  0x3fe27606a0000000ULL },
                { 8,  true,  { 20.0390625f, 0.f },    0x3fdaac4ec0000000ULL },
                { 10, true,  { 0.f, -19.9921875f },   0x3fdaaf6140000000ULL },
                { 12, false, { 0.f, -19.9921875f },   0x3fdae1cac0000000ULL },
                { 14, false, { 0.f,  19.99609375f },  0x3fe28f3b60000000ULL },
                { 17, false, { 19.99609375f, 0.f },   0x3fdae18940000000ULL },
                { 19, false, { 0.f, -19.9921875f },   0x3fdae1cac0000000ULL }
            };
            auto word = [&] (bool isSpeed)
            {
                const auto physical = document.getValue (isSpeed ? speedPath : intensityPath).toString().getDoubleValue();
                const auto normalized = static_cast<double> (static_cast<float> (
                    isSpeed ? (physical - 0.69) / (7.19 - 0.69) : physical));
                std::uint64_t bits = 0;
                static_assert (sizeof (bits) == sizeof (normalized));
                std::memcpy (&bits, &normalized, sizeof (bits));
                return bits;
            };
            auto pointer = [] (juce::Component& widget, juce::Point<float> origin,
                               juce::Point<float> displacement, bool held)
            {
                const auto now = juce::Time::getCurrentTime();
                return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), origin + displacement,
                    juce::ModifierKeys (held ? juce::ModifierKeys::leftButtonModifier : 0),
                    0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &widget, &widget, now, origin, now, 1,
                    ! displacement.isOrigin());
            };
            juce::StringArray edited;
            view.onParameterEdited = [&] (const auto& path) { edited.add (path); };
            const juce::Point<float> origin { 30.40234375f, 29.453125f };
            for (const auto& item : cases)
            {
                require (document.setValue (speedPath, 3.92).wasOk() && document.setValue (intensityPath, 0.5).wasOk(),
                         "Cannot prepare MOD drag defaults");
                edited.clear();
                view.refreshFromDocument();
                const auto before = document.toBytes();
                auto& widget = *(item.speed ? speed : intensity);
                const auto& path = item.speed ? speedPath : intensityPath;
                widget.mouseDown (pointer (widget, origin, {}, true));
                widget.mouseDrag (pointer (widget, origin, item.displacement, true));
                widget.mouseUp (pointer (widget, origin, item.displacement, false));
                const auto actual = word (item.speed);
                require (actual == item.expected, "MOD drag snapshot " + juce::String (item.snapshot)
                    + " expected " + juce::String::toHexString (static_cast<juce::int64> (item.expected))
                    + " got " + juce::String::toHexString (static_cast<juce::int64> (actual)));

                reloaded::contracts::PresetDocument expected;
                require (expected.loadData (before.getData(), before.getSize()).wasOk()
                    && expected.setValue (path, document.getValue (path)).wasOk()
                    && expected.toBytes() == document.toBytes() && edited == juce::StringArray { path },
                    "MOD drag changed or published a different control");
            }
            require (document.setValue (intensityPath, 0.5374123).wasOk(), "Cannot prepare fractional MOD drag value");
            view.refreshFromDocument();
            edited.clear();
            const auto home = document.toBytes();
            intensity->mouseDown (pointer (*intensity, origin, {}, true));
            intensity->mouseDrag (pointer (*intensity, origin, {}, true));
            require (edited.isEmpty() && document.toBytes() == home, "Stationary MOD drag published a value");
            const juce::Point<float> pastMaximum { 0.f, 400.f };
            intensity->mouseDrag (pointer (*intensity, origin, pastMaximum, true));
            intensity->mouseDrag (pointer (*intensity, origin, pastMaximum, true));
            require (word (false) == 0x3ff0000000000000ULL && edited.size() == 1,
                     "MOD drag clamp or duplicate notification differed");
            intensity->mouseDrag (pointer (*intensity, origin, {}, true));
            intensity->mouseUp (pointer (*intensity, origin, {}, false));
            require (document.toBytes() == home && edited == juce::StringArray { intensityPath, intensityPath },
                     "Returning to the drag origin lost the original fractional value");
            require (document.loadData (saved.getData(), saved.getSize()).wasOk(), "Cannot restore drag-test preset");
            view.onParameterEdited = {};
            view.refreshFromDocument();
            require (document.toBytes() == saved, "MOD drag checks changed the saved preset bytes");
        }
        int editNotifications = 0;
        view.onParameterEdited = [&] (const auto&) { ++editNotifications; };
        document.setValue ("/parameters/pedalParameters/mod:modActive", true);
        view.refreshFromDocument();
        const auto meterPreset = document.toBytes();
        const auto meterEdits = editNotifications;
        const auto staticModMeter = view.renderSnapshot();
        auto* modLED = findWidget ("modulationLED");
        require (modLED != nullptr, "MOD meter missing");
        auto* modTooltip = dynamic_cast<juce::TooltipClient*> (modLED);
        require (modTooltip != nullptr, "MOD meter tooltip missing");
        const auto staticModTooltip = modTooltip->getTooltip();
        require (staticModTooltip.endsWith (juce::String::fromUTF8 (": Medidor em tempo real indisponível; indicação estática.")),
                 "Unavailable MOD tooltip presents a numeric value as live");
        const auto modMeterBounds = modLED->getBounds();
        view.setModulationMeter (0.f, true);
        const auto darkModMeter = view.renderSnapshot();
        const auto liveModTooltip = modTooltip->getTooltip();
        require (liveModTooltip.endsWith (": Medidor em tempo real."), "Live MOD tooltip retains a static number");
        view.setModulationMeter (1.f, true);
        const auto brightModMeter = view.renderSnapshot();
        require (modTooltip->getTooltip() == liveModTooltip, "Live MOD status depends on a stale numeric value");
        const auto modMeterPixels = changedPixels (darkModMeter, brightModMeter, modMeterBounds);
        require (modMeterPixels > 50
                     && modMeterPixels == changedPixels (darkModMeter, brightModMeter, { 0, 0, 1024, 750 }),
                 "Live MOD meter changed pixels outside its declared bounds");
        png (darkModMeter, "pedals-mod-meter-dark");
        png (brightModMeter, "pedals-mod-meter-bright");
        view.setModulationMeter (1.f, false);
        require (changedPixels (staticModMeter, view.renderSnapshot(), { 0, 0, 1024, 750 }) == 0
                     && modTooltip->getTooltip() == staticModTooltip,
                 "Unavailable MOD meter retained a stale live reading");
        view.setModulationMeter (std::numeric_limits<float>::quiet_NaN(), true);
        require (changedPixels (staticModMeter, view.renderSnapshot(), { 0, 0, 1024, 750 }) == 0,
                 "Nonfinite MOD meter did not return to its static indication");
        require (document.toBytes() == meterPreset && editNotifications == meterEdits,
                 "Visual MOD meter edited the preset or published an edit");
        document.setValue ("/parameters/pedalParameters/mod:modActive", false);
        view.refreshFromDocument();
        const auto meterOffPreset = document.toBytes();
        view.setModulationMeter (1.f, true);
        const auto disabledBrightMeter = view.renderSnapshot();
        require (modTooltip->getTooltip().endsWith (": Desligado."), "Inactive MOD tooltip presents a live value");
        view.setModulationMeter (0.f, true);
        require (changedPixels (disabledBrightMeter, view.renderSnapshot(), { 0, 0, 1024, 750 }) == 0
                     && document.toBytes() == meterOffPreset && editNotifications == meterEdits,
                 "Live telemetry illuminated an inactive MOD or edited its preset");
        view.setModulationMeter (0.f, false);
        auto* knob = findWidget ("compCompressionKnob");
        require (knob != nullptr, "Bound knob missing");
        document.setValue ("/parameters/pedalParameters/compressor:compressorCompression", 0.0);
        require (knob->keyPressed (juce::KeyPress (juce::KeyPress::upKey)), "Knob keyboard action not handled");
        require (std::abs (document.getValue ("/parameters/pedalParameters/compressor:compressorCompression").toString().getDoubleValue() - 0.01) < 1.0e-12,
                 "Knob action did not update preset state by declared increment");
        auto* button = findWidget ("compActiveSwitch");
        require (button != nullptr, "Bound actuator missing");
        const auto source = juce::Desktop::getInstance().getMainMouseSource();
        const auto now = juce::Time::getCurrentTime();
        const juce::MouseEvent click (source, { 50.0f, 50.0f }, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier),
                                      1.0f, 0.0f, 0.0f, 0.0f, 0.0f, button, button, now, { 50.0f, 50.0f }, now, 1, false);
        document.setValue ("/parameters/pedalParameters/compressor:compressorActive", false);
        button->mouseDown (click);
        button->mouseUp (click);
        require (document.getValue ("/parameters/pedalParameters/compressor:compressorActive").toString() == "true"
                     && editNotifications == 2, "Actuator action did not toggle preset or publish edit");
        auto knobAX = knob->createAccessibilityHandler();
        auto* knobValue = knobAX->getValueInterface();
        require (knobAX->getRole() == juce::AccessibilityRole::slider && knobValue != nullptr
                     && knobAX->getTitle().contains (juce::String::fromUTF8 ("Compressão"))
                     && knob->getWantsKeyboardFocus(), "Knob lacks a named, focusable Portuguese AX value");
        require (knobValue->getRange().isValid() && knobValue->getRange().getMinimumValue() == 0.0
                     && knobValue->getRange().getMaximumValue() == 1.0
                     && knobValue->getRange().getInterval() == 0.01, "AX range differs from recovered knob contract");
        knobValue->setValue (0.37);
        require (std::abs (document.getValue ("/parameters/pedalParameters/compressor:compressorCompression").toString().getDoubleValue() - 0.37) < 1.e-12,
                 "AX numeric setter did not reach the bound model");
        const auto beforeNaN = document.toBytes();
        knobValue->setValue (std::numeric_limits<double>::quiet_NaN());
        require (document.toBytes() == beforeNaN, "AX accepted a nonfinite value");
        require (knob->keyPressed (juce::KeyPress (juce::KeyPress::endKey)) && knobValue->getCurrentValue() == 1.0
                     && knob->keyPressed (juce::KeyPress (juce::KeyPress::homeKey)) && knobValue->getCurrentValue() == 0.0,
                 "Home/End did not use the bound range");
        juce::String contextPath;
        juce::Component* contextSource = nullptr;
        view.onParameterContext = [&] (const auto& path, auto& source)
        { contextPath = path; contextSource = &source; };
        require (knobAX->getActions().invoke (juce::AccessibilityActionType::showMenu)
                     && contextPath == "/parameters/pedalParameters/compressor:compressorCompression"
                     && contextSource == knob, "AX MIDI action targeted the wrong parameter or anchor");
        auto buttonAX = button->createAccessibilityHandler();
        require (buttonAX->getRole() == juce::AccessibilityRole::toggleButton && buttonAX->getCurrentState().isChecked(), "Actuator AX checked state missing");
        require (buttonAX->getActions().invoke (juce::AccessibilityActionType::press)
                     && document.getValue ("/parameters/pedalParameters/compressor:compressorActive").toString() == "false"
                     && ! buttonAX->getCurrentState().isChecked(), "AX press did not use the actuator action");
        require (button->keyPressed (juce::KeyPress (juce::KeyPress::spaceKey)) && buttonAX->getCurrentState().isChecked()
                     && button->keyPressed (juce::KeyPress (juce::KeyPress::returnKey)) && ! buttonAX->getCurrentState().isChecked(), "Space/Enter actuator actions failed");
        require (button->keyPressed (juce::KeyPress (juce::KeyPress::upKey)) && buttonAX->getCurrentState().isChecked()
                     && button->keyPressed (juce::KeyPress (juce::KeyPress::downKey)) && ! buttonAX->getCurrentState().isChecked(), "Boolean arrow actions used a fractional numeric step");
        button->setEnabled (false);
        const auto beforeDisabled = document.toBytes();
        buttonAX->getActions().invoke (juce::AccessibilityActionType::press);
        buttonAX->getValueInterface()->setValue (1.0);
        require (! button->keyPressed (juce::KeyPress (juce::KeyPress::spaceKey)) && document.toBytes() == beforeDisabled,
                 "Disabled control was edited through AX or keyboard");
        button->setEnabled (true);
        buttonAX.reset();
        knobAX.reset();
        juce::Array<juce::var> renderedSections;
        for (const auto& section : { "clean", "crunch", "lead", "eq-clean", "eq-crunch", "eq-lead", "postfx", "cab-clean", "cab-crunch", "cab-lead" })
        {
            require (view.loadSection (section).wasOk(), view.missingResources().joinIntoString (", "));
            png (view.renderSnapshot(), juce::String (section) + "-amp-default");
            auto* detail = new juce::DynamicObject();
            detail->setProperty ("section", section);
            if (auto* arrow = findWidget ("left:previousMicButton")) detail->setProperty ("left_arrow_bounds", arrow->getBounds().toString());
            detail->setProperty ("widgets", view.recoveredControlCount());
            juce::StringArray accessibleNames;
            for (auto* c : view.getChildComponent (0)->getChildren())
            {
                auto* exposed = c->getNumChildComponents() == 1 && dynamic_cast<juce::TextEditor*> (c->getChildComponent (0)) != nullptr
                    ? c->getChildComponent (0) : c;
                auto ax = exposed->createAccessibilityHandler();
                if (ax->getRole() != juce::AccessibilityRole::ignored)
                {
                    require (ax->getTitle().isNotEmpty(), "Unnamed accessible control in " + juce::String (section));
                    accessibleNames.add (ax->getTitle());
                }
            }
            require (accessibleNames.size() >= 6, "Accessible controls disappeared from " + juce::String (section));
            detail->setProperty ("accessible_control_count", accessibleNames.size());
            detail->setProperty ("accessible_names", accessibleNames.joinIntoString ("; "));
            detail->setProperty ("missing_resources", view.missingResources().joinIntoString (", "));
            detail->setProperty ("behavior_gaps", view.behaviorGaps().joinIntoString ("; "));
            renderedSections.add (juce::var (detail));
        }
        require (view.loadSection ("crunch").wasOk(), "Cannot load Star radio tests");
        const auto starModePath = juce::String ("/parameters/ampParameters/crunchAmp:crunchAmpMode");
        const juce::StringArray radioNames { "normalModeButton", "thickModeButton", "thickerModeButton" };
        const juce::StringArray radioChoices { "Normal", "Encorpado", "Mais encorpado" };
        juce::Array<juce::var> starRadioEvidence;
        for (int choice = 0; choice < radioNames.size(); ++choice)
        {
            auto* radio = findWidget (radioNames[choice]);
            require (radio != nullptr, "Missing Star radio: " + radioNames[choice]);
            auto ax = radio->createAccessibilityHandler();
            const auto expectedTitle = "Star modo: " + radioChoices[choice];
            require (ax->getRole() == juce::AccessibilityRole::radioButton && ax->getTitle() == expectedTitle
                         && ax->getHelp().contains (expectedTitle), "Star radio name/help does not identify its own choice");
            require (ax->getValueInterface()->isReadOnly(), "Radio value should report selection; press chooses the option");
            require (ax->getActions().invoke (juce::AccessibilityActionType::press)
                         && document.getValue (starModePath).toString().getIntValue() == choice && ax->getCurrentState().isChecked()
                         && ax->getValueInterface()->getCurrentValueAsString() == "Selecionado", "Star AX radio action selected the wrong mode");
            for (int other = 0; other < radioNames.size(); ++other)
            {
                auto otherAX = findWidget (radioNames[other])->createAccessibilityHandler();
                require (otherAX->getCurrentState().isChecked() == (other == choice), "Star radio checked state is not exclusive");
            }
            auto* row = new juce::DynamicObject();
            row->setProperty ("widget", radioNames[choice]); row->setProperty ("title", ax->getTitle()); row->setProperty ("help", ax->getHelp());
            row->setProperty ("stored_value", document.getValue (starModePath).toString());
            row->setProperty ("stored_is_string", document.getValue (starModePath).isString());
            starRadioEvidence.add (juce::var (row));
        }
        auto* modeCycle = findWidget ("modeSwitch");
        require (modeCycle != nullptr, "Missing Star mode cycle control");
        auto cycleAX = modeCycle->createAccessibilityHandler();
        auto cycleDiagnostic = [&]
        {
            const auto raw = document.getValue (starModePath);
            const juce::String type = raw.isString() ? "string" : raw.isDouble() ? "double" : raw.isInt64() ? "int64"
                : raw.isInt() ? "int" : raw.isBool() ? "bool" : raw.isVoid() ? "void" : "other";
            juce::StringArray declarations;
            if (const auto* spec = catalog.find (starModePath))
                for (const auto& item : spec->enumValues) declarations.add (item.first + "=" + item.second);
            return " [title='" + cycleAX->getTitle() + "', value='" + cycleAX->getValueInterface()->getCurrentValueAsString()
                + "', raw='" + raw.toString() + "', type=" + type + ", enum={" + declarations.joinIntoString (", ") + "}]";
        };
        require (cycleAX->getTitle() == "Star modo" && cycleAX->getValueInterface()->getCurrentValueAsString() == "Mais encorpado",
                 "Star cycle value does not identify its current choice in Portuguese" + cycleDiagnostic());
        for (const auto& representation : juce::StringArray { "2", "2.0", "2.000", "2e0" })
        {
            document.setValue (starModePath, representation);
            const auto beforeRefresh = document.toBytes();
            const int notifications = editNotifications;
            view.refreshFromDocument();
            require (cycleAX->getValueInterface()->getCurrentValueAsString() == "Mais encorpado"
                         && document.toBytes() == beforeRefresh && editNotifications == notifications,
                     "Equivalent enum storage failed to display without rewriting the preset" + cycleDiagnostic());
        }
        for (const auto& invalid : juce::StringArray { "not-a-mode", "1.9999999999999998" })
        {
            document.setValue (starModePath, invalid);
            view.refreshFromDocument();
            require (cycleAX->getValueInterface()->getCurrentValueAsString() == invalid,
                     "Enum display coerced an unknown or merely nearby value" + cycleDiagnostic());
        }
        cycleAX->getValueInterface()->setValueAsString ("Encorpado");
        require (document.getValue (starModePath).toString().getIntValue() == 1
                     && cycleAX->getValueInterface()->getCurrentValueAsString() == "Encorpado",
                 "Portuguese AX enum choice did not update the mode" + cycleDiagnostic());
        cycleAX->getValueInterface()->setValueAsString ("2.0");
        require (document.getValue (starModePath).toString().getIntValue() == 2
                     && cycleAX->getValueInterface()->getCurrentValueAsString() == "Mais encorpado",
                 "Numeric AX enum text did not resolve its declared state" + cycleDiagnostic());
        const auto beforeInvalidEnum = document.toBytes();
        const int notificationsBeforeInvalidEnum = editNotifications;
        cycleAX->getValueInterface()->setValueAsString ("2 unknown");
        require (document.toBytes() == beforeInvalidEnum && editNotifications == notificationsBeforeInvalidEnum,
                 "Invalid enum input changed the preset" + cycleDiagnostic());
        cycleAX.reset();
        require (view.loadSection ("eq-clean").wasOk(), "Cannot load EQ test section");
        document.setValue ("/parameters/eqParameters/cleanEQ:cleanEQBand1", -12.0);
        view.refreshFromDocument();
        auto eqLow = view.renderSnapshot();
        document.setValue ("/parameters/eqParameters/cleanEQ:cleanEQBand1", 12.0);
        view.refreshFromDocument();
        auto eqHigh = view.renderSnapshot();
        auto* eqSlider = findWidget ("band1Slider");
        require (eqSlider != nullptr && eqSlider->isVisible(), "EQ slider is missing");
        const auto eqChanged = changedPixels (eqLow, eqHigh, eqSlider->getBounds());
        require (eqChanged > 100,
                 "EQ image slider did not respond to the declared value range");
        require (eqSlider->keyPressed (juce::KeyPress (juce::KeyPress::downKey)), "EQ slider action missing");
        require (std::abs (document.getValue ("/parameters/eqParameters/cleanEQ:cleanEQBand1").toString().getDoubleValue() - 11.9) < 1.0e-10,
                 "EQ slider action did not preserve its declared 0.1 increment");
        png (eqHigh, "eq-clean-band1-max");
        {
            const juce::String cutoffPath = "/parameters/eqParameters/cleanEQ:cleanEQLpf";
            document.setValue (cutoffPath, 20000.0);
            view.refreshFromDocument();
            auto* off = findWidget ("lpfEditorOffLabel");
            auto* field = findWidget ("lpfEditor");
            require (off != nullptr && field != nullptr && off->isVisible() && !field->isVisible(),
                     "Clean EQ upper limit did not show the Off field");
            auto* offEntry = dynamic_cast<juce::TextEditor*> (off->getChildComponent (0));
            auto* entry = dynamic_cast<juce::TextEditor*> (field->getChildComponent (0));
            require (offEntry != nullptr && entry != nullptr && !offEntry->isReadOnly(),
                     "Clean EQ LPF cannot be edited from Off");
            require (offEntry->onReturnKey && entry->onEscapeKey && entry->onReturnKey,
                     "Clean EQ LPF editor callbacks are missing");
            offEntry->setText ("5.0", false);
            offEntry->onReturnKey();
            require (document.getValue (cutoffPath).toString().getDoubleValue() == 5000.0
                      && field->isVisible() && entry->getText() == "5.00 kHz",
                     "Clean EQ LPF did not accept a plain kHz edit from Off");
            const auto saved = document.toBytes();
            entry->setText ("7.0", false);
            entry->onEscapeKey();
            require (entry->getText() == "5.00 kHz" && document.toBytes() == saved,
                     "Escape did not discard the pending LPF edit");
            entry->setText ("abc", false);
            entry->onReturnKey();
            require (entry->getText() == "5.00 kHz" && document.toBytes() == saved,
                     "Invalid LPF text changed the preset");
        }

        document.setValue ("/parameters/fxParameters/delay:delayTempo", 240.0);
        require (view.loadSection ("postfx").wasOk(), "Cannot load post-FX test section");
        auto* tapButton = findWidget ("delayTapButton");
        require (tapButton != nullptr, "Tap button missing");
        const juce::Component::SafePointer<juce::Component> tapLifetime (tapButton);
        const auto tapBounds = tapButton->getBounds();
        const auto beforeTapAnimation = document.toBytes();
        const auto beforeTapNotifications = editNotifications;
        auto lastTapFrame = view.renderSnapshot();
        const auto tapStarted = juce::Time::getMillisecondCounterHiRes();
        juce::Array<juce::var> tapTransitions;
        while (tapTransitions.size() < 3 && juce::Time::getMillisecondCounterHiRes() - tapStarted < 2000.0)
        {
            view.refreshFromDocument(); // Frequent refresh must not restart the beat.
            juce::Thread::sleep (20);
            juce::Timer::callPendingTimersSynchronously();
            auto nextFrame = view.renderSnapshot();
            const auto changed = changedPixels (lastTapFrame, nextFrame, { 0, 0, 1024, 750 });
            if (changed != 0)
            {
                require (changed > 50 && changed == changedPixels (lastTapFrame, nextFrame, tapBounds),
                         "Tap animation changed pixels outside its own control");
                tapTransitions.add (juce::Time::getMillisecondCounterHiRes() - tapStarted);
                png (nextFrame, "postfx-tap-transition-" + juce::String (tapTransitions.size()));
                lastTapFrame = nextFrame;
            }
        }
        require (tapTransitions.size() == 3, "Unpressed tap light did not alternate with the message-thread timer");
        require (document.toBytes() == beforeTapAnimation && editNotifications == beforeTapNotifications,
                 "Visual tap timer edited the preset or published an edit");

        // The event spacing is 500 ms even when the message thread drains the
        // two presses at an unrelated cadence.
        const juce::Time firstTapTime (juce::Time::currentTimeMillis() - 1000);
        const juce::MouseEvent tapPress (source, { 10.0f, 10.0f }, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier),
                                         1.0f, 0.0f, 0.0f, 0.0f, 0.0f, tapButton, tapButton,
                                         firstTapTime, { 10.0f, 10.0f }, firstTapTime, 1, false);
        tapButton->mouseDown (tapPress);
        auto heldTapFrame = view.renderSnapshot();
        for (int i = 0; i < 9; ++i)
        {
            juce::Thread::sleep (20);
            juce::Timer::callPendingTimersSynchronously();
        }
        require (changedPixels (heldTapFrame, view.renderSnapshot(), tapBounds) == 0,
                 "Tap's pressed image changed with the blink phase");
        tapButton->mouseUp (tapPress); // First tap does not publish a tempo.
        require (document.toBytes() == beforeTapAnimation && editNotifications == beforeTapNotifications,
                 "First tap or its timer unexpectedly edited the preset");

        const juce::Time secondTapTime (firstTapTime.toMilliseconds() + 500);
        const juce::MouseEvent secondTap (source, { 10.0f, 10.0f }, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier),
                                          1.0f, 0.0f, 0.0f, 0.0f, 0.0f, tapButton, tapButton,
                                          secondTapTime, { 10.0f, 10.0f }, secondTapTime, 1, false);
        tapButton->mouseDown (secondTap);
        require (editNotifications == beforeTapNotifications + 1 && document.toBytes() != beforeTapAnimation,
                 "Delay Tap did not publish its second press before release");
        require (document.getValue ("/parameters/fxParameters/delay:delayTempo").toString().getDoubleValue() == 120.0,
                 "Tap tempo followed callback timing instead of the 500 ms mouse event spacing");
        const auto afterSecondPress = document.toBytes();
        tapButton->mouseUp (secondTap);
        require (document.toBytes() == afterSecondPress && editNotifications == beforeTapNotifications + 1,
                 "Delay Tap published twice for one press");

        // At 40 BPM the next half-beat is 750 ms. A deadline already
        // scheduled at 120 or 240 BPM must be delivered before then.
        require (document.setValue ("/parameters/fxParameters/delay:delayTempo", 40.0).wasOk(),
                 "Cannot edit the delay tempo for the tap timer test");
        view.refreshFromDocument();
        const auto tempoChangedAt = juce::Time::getMillisecondCounterHiRes();
        const auto captureTap = [&] { return tapButton->createComponentSnapshot (tapButton->getLocalBounds()); };
        const auto waitForTapEdge = [&] (const juce::Image& initial, double timeoutMs)
        {
            const auto started = juce::Time::getMillisecondCounterHiRes();
            while (juce::Time::getMillisecondCounterHiRes() - started < timeoutMs)
            {
                juce::Thread::sleep (12);
                juce::Timer::callPendingTimersSynchronously();
                if (changedPixels (initial, captureTap(), initial.getBounds()) > 50)
                    return juce::Time::getMillisecondCounterHiRes();
            }
            return 0.0;
        };
        const auto pendingEdge = waitForTapEdge (captureTap(), 475.0);
        require (pendingEdge > tempoChangedAt, "Changing tempo restarted the pending TAP half-beat");
        const auto slowerEdge = waitForTapEdge (captureTap(), 1100.0);
        require (slowerEdge - pendingEdge > 600.0, "TAP did not adopt the slower cadence after the pending edge");
        require (editNotifications == beforeTapNotifications + 1, "Changing the light cadence emitted an edit");

        document.setValue ("/parameters/fxParameters/delay:delaySyncMode", 0);
        view.refreshFromDocument();
        auto* syncSwitch = findWidget ("delaySyncSwitch");
        require (syncSwitch != nullptr && syncSwitch->keyPressed (juce::KeyPress (juce::KeyPress::upKey)), "Delay sync action missing");
        require (document.getValue ("/parameters/fxParameters/delay:delaySyncMode").toString().getIntValue() == 1,
                 "Delay enum keyboard action did not select the next declared state");
        auto* decay = findWidget ("reverbDecaySlider");
        require (decay != nullptr && decay->isVisible() && decay->getHeight() == 188, "Decay fader is missing from its Reloaded column");
        document.setValue ("/parameters/fxParameters/reverb:reverbDecay", 60.0);
        view.refreshFromDocument();
        require (decay->keyPressed (juce::KeyPress (juce::KeyPress::downKey)), "Reverb slider action missing");
        require (std::abs (document.getValue ("/parameters/fxParameters/reverb:reverbDecay").toString().getDoubleValue() - 59.99) < 1.0e-10,
                 "Reverb slider did not edit the real preset path");

        {
            // Original R9 editor snapshots 2, 3 and 5. A click away from
            // the thumb selects the track position even if DRAG has zero motion.
            const auto saved = document.toBytes();
            const juce::String cutPath = "/parameters/fxParameters/reverb:reverbHighCut";
            const juce::String decayPath = "/parameters/fxParameters/reverb:reverbDecay";
            const auto pressTrack = [] (juce::Component& fader, double archivedY)
            {
                const auto y = 24.0 + (archivedY - 24.0) * (fader.getHeight() - 48) / 86.0;
                const juce::Point<float> point { fader.getWidth() * 0.5f, static_cast<float> (y) };
                const auto now = juce::Time::getCurrentTime();
                const auto event = [&] (bool pressed, bool dragged)
                {
                    return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), point,
                        juce::ModifierKeys (pressed ? juce::ModifierKeys::leftButtonModifier : 0),
                        0.f, 0.f, 0.f, 0.f, 0.f, &fader, &fader, now, point, now, 1, dragged);
                };
                fader.mouseDown (event (true, false));
                fader.mouseDrag (event (true, true));
                fader.mouseUp (event (false, true));
            };
            auto* highCut = findWidget ("reverbHcfSlider");
            auto* decayFader = findWidget ("reverbDecaySlider");
            require (highCut != nullptr && decayFader != nullptr, "Reverb track controls missing");
            require (document.setValue (cutPath, 4000.0).wasOk()
                     && document.setValue (decayPath, 1.9249495539395869).wasOk(), "Cannot prepare reverb click baseline");
            view.refreshFromDocument();
            const auto beforeEdits = editNotifications;
            pressTrack (*highCut, 21.96484375);
            require (document.getValue (cutPath).toString().getDoubleValue() == 800.0, "Inverted high cut did not reach 800 Hz");
            pressTrack (*highCut, 112.95703125);
            require (document.getValue (cutPath).toString().getDoubleValue() == 5000.0, "Inverted high cut did not reach 5 kHz");
            pressTrack (*decayFader, 43.96484375);
            const auto seconds = document.getValue (decayPath).toString().getDoubleValue();
            require (std::abs (seconds - 16.748375351036188) < 1e-10
                     && editNotifications == beforeEdits + 3, "Reverb track clicks did not preserve the archived value and edit count");
            const auto afterEdits = document.toBytes();
            pressTrack (*decayFader, 43.96484375);
            require (document.toBytes() == afterEdits && editNotifications == beforeEdits + 3,
                     "Pressing the existing fader thumb changed its value");
           #if JUCE_MAC
            const auto dragFader = [&] (bool option)
            {
                const auto y = 24.0 + (43.96484375 - 24.0) * (decayFader->getHeight() - 48) / 86.0;
                const juce::Point<float> start { decayFader->getWidth() * 0.5f, static_cast<float> (y) };
                const auto now = juce::Time::getCurrentTime();
                const auto faderEvent = [&] (float offset, bool held)
                {
                    const auto flags = (option ? juce::ModifierKeys::altModifier : 0)
                        | (held ? juce::ModifierKeys::leftButtonModifier : 0);
                    return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(),
                        start.translated (0.f, offset), juce::ModifierKeys (flags),
                        0.f, 0.f, 0.f, 0.f, 0.f, decayFader, decayFader, now, start, now, 1, offset != 0.f);
                };
                decayFader->mouseDown (faderEvent (0.f, true));
                require (document.toBytes() == afterEdits, "Fader drag jumped when pressing its thumb");
                decayFader->mouseDrag (faderEvent (-16.f, true));
                decayFader->mouseUp (faderEvent (-16.f, false));
                const auto moved = document.getValue (decayPath).toString().getDoubleValue() - seconds;
                require (document.loadData (afterEdits.getData(), afterEdits.getSize()).wasOk(), "Cannot restore fader drag");
                view.refreshFromDocument();
                return moved;
            };
            const auto normal = dragFader (false);
            const auto precise = dragFader (true);
            require (normal * precise > 0.0 && std::abs (precise) < std::abs (normal),
                     "Option drag did not give the fader a smaller adjustment in the same direction");
           #endif
            require (document.loadData (saved.getData(), saved.getSize()).wasOk(), "Cannot restore reverb click fixture");
            view.refreshFromDocument();
        }

        require (view.loadSection ("cab-clean").wasOk(), "Cannot load cab test section");
        require (tapLifetime == nullptr, "Section reload retained the old tap control");
        const auto afterTapUnload = document.toBytes();
        const auto notificationsAfterTapUnload = editNotifications;
        const auto frameAfterTapUnload = view.renderSnapshot();
        juce::Thread::sleep (150);
        juce::Timer::callPendingTimersSynchronously();
        require (document.toBytes() == afterTapUnload && editNotifications == notificationsAfterTapUnload
                     && changedPixels (frameAfterTapUnload, view.renderSnapshot(), { 0, 0, 1024, 750 }) == 0,
                 "The new section changed after unloading the tap timer");
        auto* micPosition = findWidget ("left:positionKnob");
        document.setValue ("/parameters/cabParameters:leftCabPosition", 0.5);
        require (micPosition != nullptr && micPosition->keyPressed (juce::KeyPress (juce::KeyPress::upKey)), "Cab position action missing");
        require (std::abs (document.getValue ("/parameters/cabParameters:leftCabPosition").toString().getDoubleValue() - 0.501) < 1.0e-10,
                 "Cab panel changed an incorrect preset path or increment");
        const auto micBank = reloaded::app::effectiveCabinetIndex (document);
        auto* microphone = findWidget ("left:micCab" + juce::String (micBank) + "SelectionComboBox");
        require (microphone != nullptr && microphone->isVisible(), "Current microphone selector missing");
        auto micAX = microphone->createAccessibilityHandler();
        require (micAX->getRole() == juce::AccessibilityRole::comboBox && micAX->getTitle().isNotEmpty()
                     && micAX->getActions().contains (juce::AccessibilityActionType::press)
                     && micAX->getActions().contains (juce::AccessibilityActionType::showMenu), "Microphone selector lacks named AX menu actions");
        micAX->getValueInterface()->setValue (3.0);
        require (document.getValue ("/parameters/cabParameters:leftCab" + juce::String (micBank) + "MicType").toString().getIntValue() == 3,
                 "Microphone AX selection edited the wrong cabinet bank");
        for (const auto& pair : { std::pair<const char*, const char*> { "left:cabActiveSwitch", "leftCabActive" },
                                  { "left:cabPhaseButton", "leftCabPhase" }, { "left:roomSwitch", "leftRoomActive" } })
        {
            auto* c = findWidget (pair.first);
            require (c != nullptr, "Cab toggle missing: " + juce::String (pair.first));
            const auto path = "/parameters/cabParameters:" + juce::String (pair.second);
            document.setValue (path, false);
            auto ax = c->createAccessibilityHandler();
            require (ax->getRole() == juce::AccessibilityRole::toggleButton && ax->getTitle().isNotEmpty()
                         && ax->getActions().invoke (juce::AccessibilityActionType::toggle)
                         && document.getValue (path).toString() == "true" && ax->getCurrentState().isChecked(),
                     "Cab toggle AX binding failed: " + juce::String (pair.first));
        }
        auto* report = new juce::DynamicObject();
        report->setProperty ("passed", true);
        report->setProperty ("section", "pedals");
        report->setProperty ("declared_and_rendered_widgets", pedalControlCount);
        report->setProperty ("missing_resources", view.missingResources().joinIntoString (", "));
        report->setProperty ("knob_changed_pixels", knobPixels);
        report->setProperty ("led_changed_pixels", ledPixels);
        report->setProperty ("modulation_meter_changed_pixels", modMeterPixels);
        report->setProperty ("modulation_meter_bounds_fallback_off_and_preset_isolation", "passed");
        report->setProperty ("widget_to_state_edit_notifications", editNotifications);
        report->setProperty ("additional_rendered_sections", renderedSections);
        report->setProperty ("eq_slider_changed_pixels", eqChanged);
        report->setProperty ("eq_postfx_cab_state_actions", "passed");
        report->setProperty ("tap_unpressed_transitions_elapsed_ms_at_240_bpm", tapTransitions);
        report->setProperty ("tap_animation_bounds_pressed_image_document_and_unload_guards", "passed");
        report->setProperty ("tap_pending_edge_after_40_bpm_edit_ms", pendingEdge - tempoChangedAt);
        report->setProperty ("tap_next_40_bpm_half_beat_ms", slowerEdge - pendingEdge);
        report->setProperty ("accessibility_value_actions_keyboard_and_disabled_guard", "passed");
        report->setProperty ("mod_wheel_fractional_magnitude_residue_bounds_and_ignored_page", "passed");
        report->setProperty ("mod_drag_prepared_snapshot_matches", 8);
        report->setProperty ("mod_drag_clamp_stationary_and_origin", "passed");
        report->setProperty ("mod_context_dispatch_declared_default_reset_and_disabled_guard", "passed");
        report->setProperty ("context_anchor_matches_requesting_keyboard_and_AX_control", "passed");
        report->setProperty ("accessibility_mic_menu_power_phase_and_room", "passed");
        report->setProperty ("star_radio_names_help_selection_and_portuguese_cycle", starRadioEvidence);
        report->setProperty ("accessibility_test_scope", "Handlers instantiated directly without a native window; OS VoiceOver and visible focus require separate GUI review.");
        report->setProperty ("original_reference_screenshot_compared", false);
        report->setProperty ("scope", "Own renderer against recovered XML/asset data; no Windows UI execution or DSP claim");
        const auto json = juce::JSON::toString (juce::var (report), true);
        require (output.getChildFile ("product-view-tests.json").replaceWithText (json), "Cannot write report");
        std::cout << json << std::endl;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Recovered product view test failed: " << error.what() << std::endl;
        return 1;
    }
    return 0;
}
