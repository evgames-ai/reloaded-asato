#include "MidiMappingsPanel.h"
#include "NativeMidiController.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string_view>
#if JUCE_MAC
#include <CoreFoundation/CoreFoundation.h>
#endif

namespace
{
using Panel = reloaded::app::MidiMappingsPanel;
using Document = reloaded::midi::storage::MidiMapDocument;
using Route = reloaded::midi::storage::MidiRoute;
juce::String utf8 (const char* text) { return juce::String::fromUTF8 (text); }

// Dispatches only this test process's JUCE/CF messages, without showing a peer
// window or injecting input into the user's app. TextEditor onTextChange is
// asynchronous even when setText is the local test action.
void pump()
{
#if JUCE_MAC
    for (int i = 0; i < 5; ++i) CFRunLoopRunInMode (kCFRunLoopDefaultMode, 0.001, true);
#elif JUCE_MODAL_LOOPS_PERMITTED
    juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
#else
    throw std::runtime_error ("This component test needs the Mac run loop or JUCE modal-loop support");
#endif
}

template<class T>
T& named (juce::Component& parent, const juce::String& name)
{
    for (auto* child : parent.getChildren())
        if (auto* control = dynamic_cast<T*> (child); control != nullptr && control->getName() == name) return *control;
    throw std::runtime_error (("Missing real control: " + name).toStdString());
}

juce::Button& button (juce::Component& parent, const juce::String& text)
{
    for (auto* child : parent.getChildren())
        if (auto* control = dynamic_cast<juce::Button*> (child); control != nullptr && control->getButtonText() == text) return *control;
    throw std::runtime_error (("Missing real button: " + text).toStdString());
}

juce::TableListBox& table (juce::Component& parent)
{
    for (auto* child : parent.getChildren()) if (auto* control = dynamic_cast<juce::TableListBox*> (child)) return *control;
    throw std::runtime_error ("Missing real routing table");
}

void click (juce::Button& control, bool dispatchPending = true)
{
    if (! control.isEnabled()) throw std::runtime_error (("Cannot click disabled button: " + control.getButtonText()).toStdString());
    const auto source = juce::Desktop::getInstance().getMainMouseSource();
    const auto now = juce::Time::getCurrentTime();
    const auto point = control.getLocalBounds().toFloat().getCentre();
    const juce::MouseEvent event (source, point, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier),
        1, 0, 0, 0, 0, &control, &control, now, point, now, 1, false);
    static_cast<juce::Component&> (control).mouseDown (event);
    static_cast<juce::Component&> (control).mouseUp (event);
    if (dispatchPending) pump();
}

void selectType (Panel& panel, const juce::String& id)
{
    const auto& types = reloaded::midi::storage::midiTypes();
    for (std::size_t i = 0; i < types.size(); ++i)
        if (types[i].id == id)
        {
            named<juce::ComboBox> (panel, "Modo MIDI").setSelectedId (int (i) + 1, juce::sendNotificationSync);
            pump();
            return;
        }
    throw std::runtime_error ("Unknown test MIDI mode");
}

juce::String kind (const juce::var& value)
{
    if (value.isInt()) return "int"; if (value.isInt64()) return "int64"; if (value.isBool()) return "bool";
    if (value.isDouble()) return "double"; if (value.isString()) return "string"; if (value.isBinaryData()) return "binary";
    if (value.isArray()) return "array"; if (value.isVoid()) return "void"; return "other";
}

bool sameVariant (const juce::var& a, const juce::var& b)
{
    juce::MemoryOutputStream first, second;
    a.writeToStream (first); b.writeToStream (second);
    return first.getMemoryBlock() == second.getMemoryBlock();
}

struct MockHost
{
    static constexpr const char* foreignKey = "-8453422233412345678";
    int changed = 0, imports = 0, exports = 0, cancellations = 0, learns = 0, parseCalls = 0;
    int learnedIndex = -2, savedIndex = -2;
    bool learning = false, targetSaved = false;
    Route learned;
    juce::String status;
    void attach (Panel& panel)
    {
        panel.targetsForType = [] (const juce::String& type)
        {
            const auto* spec = reloaded::midi::storage::findMidiType (type);
            if (spec == nullptr) return std::vector<Panel::Choice>{};
            using K = reloaded::midi::storage::TargetKind;
            if (spec->targetKind == K::preset) return std::vector<Panel::Choice>{{"42",utf8("Fábrica — Limpo")},{"-9223372036854775808","Alpha"}};
            if (spec->targetKind == K::action) return std::vector<Panel::Choice>{{"tapTempo","Tap tempo"},{"presetIncrement",utf8("Próximo preset")}};
            if (spec->targetKind == K::presetStep) return std::vector<Panel::Choice>{};
            return std::vector<Panel::Choice>{{"inputGain","Ganho de entrada"},{"drive1Gain","Drive 1981"},{"gateActive","Gate ativo"}};
        };
        panel.parseValue = [this] (const Route& row, const juce::String& text, juce::var& output)
        {
            ++parseCalls;
            if (text == "invalid") return juce::Result::fail (utf8("Valor inválido para este teste."));
            output = row.type.endsWith ("preset_inc") ? juce::var (text.getIntValue()) : juce::var (text.getDoubleValue());
            return juce::Result::ok();
        };
        panel.validateRoute = [] (const Route& row)
        {
            const auto* spec = reloaded::midi::storage::findMidiType (row.type);
            if (spec == nullptr || row.midiChannel < 0 || row.midiChannel > 15) return juce::Result::fail ("Invalid test route");
            if (row.type.endsWith("dec_inc") && (row.data2 < 0 || row.data2 > 127))
                return juce::Result::fail ("Invalid paired MIDI number");
            if (spec->targetKind != reloaded::midi::storage::TargetKind::presetStep && row.target.isEmpty())
                return juce::Result::fail ("Choose a test target");
            return juce::Result::ok();
        };
        panel.onMappingsChanged = [this] {++changed;};
        panel.onImport = [this] {++imports;}; panel.onExport = [this] {++exports;};
        panel.onCancelLearn = [this,&panel] {++cancellations;learning=false;panel.setLearning(false);};
        panel.onLearnRequested = [this,&panel] (int index, const Route& row)
        {++learns;learning=true;learnedIndex=index;learned=row;panel.setLearning(true);};
        panel.onRouteSaved = [this] (int index, bool reassociate) {savedIndex=index;targetSaved=reassociate;};
        panel.unresolvedPreset = [] (const Route& row) {return row.type.endsWith("_preset") && row.target == foreignKey;};
        panel.routeDiagnostic = [] (const Route& row) {return row.target == foreignKey ? utf8("Preset estrangeiro não identificado") : juce::String{};};
        panel.onStatus = [this] (const juce::String& text) {status=text;};
        panel.beginNew(); pump();
    }
};

void fixture (Document& document, const juce::var& value, const juce::String& type = "cc_value",
              const juce::String& target = "inputGain", int data2 = 127)
{
    juce::ValueTree map ("midiMap"); map.appendChild (juce::ValueTree ("subModels"), nullptr);
    juce::ValueTree list ("listElements"), row ("_0");
    row.setProperty ("_xml_", "midiRoutingModel.xml", nullptr);
    row.setProperty ("routingID", juce::int64 (0xfedcba98u), nullptr);
    row.setProperty ("enabled", "true", nullptr); row.setProperty ("type", type, nullptr); row.setProperty ("target", target, nullptr);
    row.setProperty ("midiChannel", "15", nullptr); row.setProperty ("data1", "74", nullptr); row.setProperty ("data2", data2, nullptr);
    row.setProperty ("value", value, nullptr); row.setProperty ("futureFlag", juce::int64 (0x123456789abcdefll), nullptr);
    juce::ValueTree future ("futureRouteNode"); const unsigned char data[]{0,255,42,0};
    future.setProperty ("bytes", juce::var (data,sizeof data), nullptr); row.appendChild (future,nullptr);
    list.appendChild (row,nullptr); map.appendChild (list,nullptr);
    const auto result=document.copyFromTree(map);
    if(result.failed())throw std::runtime_error(result.getErrorMessage().toStdString());
}

void check (bool condition, const juce::String& message)
{
    if (!condition) throw std::runtime_error (message.toStdString());
}

void drainLearnCallbacks()
{
    auto reached = std::make_shared<bool> (false);
    check (juce::MessageManager::callAsync ([reached] { *reached = true; }), "Cannot post the MIDI test queue barrier");
    for (int attempt = 0; attempt < 50 && !*reached; ++attempt) pump();
    check (*reached, "The MIDI test queue did not drain");
}

// Run the Petrucci event ordering through the actual Asato panel and controller.
// The release has one appearance, so exercise both a selected and a new mapping.
void queuedLearnCase (const reloaded::contracts::ParameterCatalog& catalog,
                      const juce::File& presetRoot, bool selected, std::string_view action)
{
    using namespace reloaded::app;
    const auto presetFile = presetRoot.getChildFile ("Default.xml");
    reloaded::contracts::PresetDocument preset;
    check (preset.load (presetFile).wasOk(), "Cannot load Default for MIDI Learn");
    NativeMidiController controller (catalog, preset);
    check (controller.initialize (presetRoot, {presetFile}).wasOk(), "Cannot initialize the MIDI controller");
    auto& map = controller.map();
    check (map.copyFromTree (juce::ValueTree ("midiMap")).wasOk(), "Cannot seed a private map");
    Route other;
    other.type = "cc_value";
    other.target = "gateActive";
    other.midiChannel = 2;
    other.data1 = 70;
    other.value = "true";
    check (map.appendRoute (101, other).wasOk(), "Cannot seed an unrelated mapping");
    Route original = other;
    original.target = "inputGain";
    original.midiChannel = 0;
    original.data1 = 21;
    original.value = "-8";
    check (map.appendRoute (102, original).wasOk(), "Cannot seed the selected mapping");
    controller.rebuild();
    const auto originalBytes = map.toBytes();
    const auto otherTree = map.routeAt (0).raw.createCopy();

    Panel panel (map);
    panel.setVisible (true);
    panel.targetsForType = [] (const juce::String&)
    {
        return std::vector<Panel::Choice> {{ "inputGain", "Input gain" }, { "outputGain", "Output gain" }};
    };
    Route accepted;
    auto start = juce::Result::fail ("Learn did not call the controller");
    panel.onLearnRequested = [&] (int index, const Route& draft)
    {
        check (index == (selected ? 1 : -1), "Learn used a different row");
        accepted = draft;
        start = controller.beginLearning (draft, index);
        panel.setLearning (start.wasOk());
    };
    panel.onCancelLearn = [&]
    {
        controller.cancelLearning();
        panel.setLearning (false);
    };

    auto& mode = named<juce::ComboBox> (panel, uiText ("MIDI mode", "Modo MIDI"));
    auto& target = named<juce::ComboBox> (panel, uiText ("MIDI target", "Destino MIDI"));
    auto& channel = named<juce::ComboBox> (panel, uiText ("MIDI channel", "Canal MIDI"));
    auto& value = named<juce::TextEditor> (panel, uiText ("MIDI value", "Valor MIDI"));
    auto& learn = button (panel, uiText ("Learn event", "Aprender evento"));
    const auto modeId = [&] (const juce::String& id)
    {
        const auto& types = reloaded::midi::storage::midiTypes();
        const auto found = std::find_if (types.begin(), types.end(), [&] (const auto& spec) { return spec.id == id; });
        check (found != types.end(), "Missing MIDI mode");
        return static_cast<int> (found - types.begin()) + 1;
    };
    if (selected)
        panel.selectRoute (1);
    else
    {
        panel.beginNew();
        mode.setSelectedId (modeId ("cc_value"), juce::sendNotificationSync);
        target.setSelectedId (1, juce::sendNotificationSync);
        value.setText ("-8", true);
    }
    drainLearnCallbacks();
    const auto arm = [&]
    {
        click (learn, false);
        check (start.wasOk() && controller.isLearning(), start.getErrorMessage());
    };
    const bool retarget = action != "channel" && action != "mode" && action != "value" && action != "value-revert";
    const bool newer = action == "newer" || action == "newer-language";
    const bool revert = action == "value-revert";
    const bool absolute = action == "mode";
    const bool cancelled = newer || revert || action == "cancel" || action == "select-row";
    if (revert)
    {
        value.setText ("-3.25", true);
        drainLearnCallbacks();
    }
    if (newer || revert || action == "restart")
        arm();

    if (retarget)
        check (target.keyPressed (juce::KeyPress (juce::KeyPress::downKey))
                   && panel.form().target == "outputGain", "Cannot queue a new destination");
    else if (action == "channel")
        check (channel.keyPressed (juce::KeyPress (juce::KeyPress::downKey))
                   && panel.form().midiChannel == 1, "Cannot queue a new channel");
    else if (absolute)
        mode.setSelectedId (modeId ("cc_absolute"), juce::sendNotificationAsync);
    else
        value.setText (revert ? juce::String ("-8") : uiText ("-3.25", "−3,25"), true);

    if (action == "drained") drainLearnCallbacks();
    if (!newer && !revert) arm();
    if (action == "cancel")
        click (button (panel, uiText ("Cancel learning", "Cancelar aprendizado")), false);
    if (action == "select-row")
        panel.selectRoute (0);
    if (action == "language-refresh" || action == "newer-language")
    {
        setUiLanguage (isPortuguese() ? UiLanguage::english : UiLanguage::portuguese);
        panel.refreshLanguage();
        check (button (panel, uiText ("Cancel learning", "Cancelar aprendizado")).isEnabled(),
               "Relabeling hid the active lesson");
    }
    if (action != "immediate") drainLearnCallbacks();
    check (controller.isLearning() == !cancelled, "A queued edit changed whether Learn should be armed");
    check (accepted.target == (retarget && !newer ? "outputGain" : "inputGain")
               && accepted.type == (absolute ? "cc_absolute" : "cc_value")
               && accepted.midiChannel == (action == "channel" ? 1 : 0),
           "Learn did not accept the intended draft");

    const auto cc = [] (NativeMidiController& receiver, int level, double time)
    {
        const std::array<std::uint8_t,3> bytes { 0xb3, 74, static_cast<std::uint8_t> (level) };
        return receiver.process (bytes.data(), bytes.size(), time);
    };
    const auto beforeCapture = preset.toBytes();
    if (absolute)
    {
        for (int i = 0; i < 3; ++i)
            check (!cc (controller, 10 + i, 1000.0 + 100.0 * i).learned, "Learn completed early");
    }
    else
        check (!cc (controller, 127, 1000.0).learned, "Learn completed before release");
    const auto result = cc (controller, absolute ? 100 : 0, absolute ? 1300.0 : 1100.0);
    panel.setLearning (controller.isLearning());
    drainLearnCallbacks();
    check (result.learned == !cancelled && !controller.isLearning() && result.error.isEmpty()
               && result.parametersChanged == 0 && preset.toBytes() == beforeCapture,
           "The synthetic CC was routed during capture or Learn did not finish");
    check (map.routeAt (0).raw.isEquivalentTo (otherTree), "An unrelated route changed");
    if (cancelled)
    {
        check (map.toBytes() == originalBytes, "Cancelling changed the session map");
        return;
    }

    juce::MemoryOutputStream saved;
    controller.stateForSave().writeToStream (saved);
    const auto state = juce::ValueTree::readFromData (saved.getData(), saved.getDataSize());
    NativeMidiController reopened (catalog, preset);
    check (reopened.initialize (presetRoot, {presetFile}, state).wasOk(), "Cannot restore the learned route");
    const auto learned = reopened.map().routeAt (result.learnedIndex);
    check (learned.target == accepted.target && learned.type == accepted.type
               && learned.midiChannel == 3 && learned.data1 == 74, "The restored route is incorrect");
    const auto path = "/parameters:" + accepted.target;
    check (preset.setValue (path, 0.0).wasOk(), "Cannot zero the fixture gain");
    check (cc (reopened, 127, 2000.0).parametersChanged == 1, "The restored binding did not drive its parameter");
    const auto expected = absolute ? 24.0 : (action == "value" ? -3.25 : -8.0);
    check (std::abs (preset.getValue (path).toString().getDoubleValue() - expected) < 1.0e-6,
           "The restored binding drove the wrong value");
}

int runQueuedLearn (const juce::File& resources, const juce::File& output)
{
    using namespace reloaded::app;
    juce::ScopedJuceInitialiser_GUI gui;
    reloaded::contracts::ParameterCatalog catalog;
    check (catalog.load (resources.getChildFile ("models")).wasOk(), "Cannot load the parameter catalog");
    juce::Array<juce::var> cases;
    int passed = 0;
    for (const auto language : {UiLanguage::english, UiLanguage::portuguese})
        for (const auto selected : {false, true})
            for (const auto* action : {"destination", "channel", "mode", "value", "drained", "newer",
                                       "immediate", "cancel", "select-row", "language-refresh",
                                       "newer-language", "restart", "value-revert"})
            {
                setUiLanguage (language);
                auto result = std::make_unique<juce::DynamicObject>();
                result->setProperty ("language", language == UiLanguage::english ? "en" : "pt");
                result->setProperty ("selected_route", selected);
                result->setProperty ("case", action);
                try
                {
                    queuedLearnCase (catalog, resources.getChildFile ("presets"), selected, action);
                    result->setProperty ("passed", true);
                    ++passed;
                }
                catch (const std::exception& error)
                {
                    result->setProperty ("passed", false);
                    result->setProperty ("failure", utf8 (error.what()));
                }
                cases.add (juce::var (result.release()));
            }
    juce::DynamicObject::Ptr report = new juce::DynamicObject;
    report->setProperty ("cases", cases);
    report->setProperty ("passed", passed);
    report->setProperty ("physical_devices_opened", false);
    check (output.getParentDirectory().createDirectory().wasOk(), "Cannot create the evidence directory");
    const auto json = juce::JSON::toString (juce::var (report.get()), true);
    check (output.replaceWithText (json + "\n"), "Cannot write MIDI Learn evidence");
    std::cout << json << '\n';
    return passed == cases.size() ? 0 : 1;
}

struct MidiEditFixture
{
    using Controller = reloaded::app::NativeMidiController;

    juce::File presetRoot, defaultPreset;
    const reloaded::contracts::ParameterCatalog& catalog;
    reloaded::contracts::PresetDocument preset;
    Controller controller;
    Panel panel;
    juce::String status;
    juce::Result armed = juce::Result::fail ("The panel has not requested Learn");
    std::optional<double> capturedFrom;

    MidiEditFixture (const reloaded::contracts::ParameterCatalog& catalog, const juce::File& root)
        : presetRoot (root), defaultPreset (root.getChildFile ("Default.xml")),
          catalog (catalog), controller (catalog, preset), panel (controller.map())
    {
        check (preset.load (defaultPreset).wasOk(), "Could not load Default");
        check (controller.initialize (presetRoot, {defaultPreset}).wasOk(), "Could not start MIDI controller");
        panel.targetsForType = [] (const juce::String&)
        {
            return std::vector<Panel::Choice> {{"inputGain", "Input gain"}, {"outputGain", "Output gain"},
                                               {"gateActive", "Gate"}, {"drive1Active", "Drive"}};
        };
        panel.parseValue = [&] (const auto& row, const auto& text, auto& out) { return controller.parseEditorValue (row, text, out); };
        panel.validateRoute = [&] (const auto& row) { return controller.validateForm (row); };
        panel.onMappingsChanged = [&] { controller.rebuild(); };
        panel.onRouteSaved = [&] (int index, bool chosen) { controller.routeSaved (index, chosen); };
        panel.onLearnRequested = [&] (int index, const auto& row)
        {
            armed = controller.beginLearning (row, index, capturedFrom);
            panel.setLearning (armed.wasOk());
        };
        panel.onCancelLearn = [&] { controller.cancelLearning(); panel.setLearning (false); };
        panel.onStatus = [&] (const auto& text) { status = text; };
        panel.setVisible (true);
        panel.beginNew();
    }

    void mode (const juce::String& id, juce::NotificationType notification = juce::sendNotificationSync)
    {
        const auto& types = reloaded::midi::storage::midiTypes();
        const auto found = std::find_if (types.begin(), types.end(), [&] (const auto& spec) { return spec.id == id; });
        check (found != types.end(), "Missing test mode");
        named<juce::ComboBox> (panel, reloaded::app::uiText ("MIDI mode", "Modo MIDI"))
            .setSelectedId (static_cast<int> (found - types.begin()) + 1, notification);
    }

    juce::ComboBox& target() { return named<juce::ComboBox> (panel, reloaded::app::uiText ("MIDI target", "Destino MIDI")); }
    juce::TextEditor& value() { return named<juce::TextEditor> (panel, reloaded::app::uiText ("MIDI value", "Valor MIDI")); }

    void learn()
    {
        click (button (panel, reloaded::app::uiText ("Learn event", "Aprender evento")), false);
    }

    void cancel()
    {
        click (button (panel, reloaded::app::uiText ("Cancel learning", "Cancelar aprendizado")), false);
    }

    Controller::ProcessResult send (std::uint8_t statusByte, std::uint8_t number, std::uint8_t level, double time)
    {
        const std::array bytes {statusByte, number, level};
        auto result = controller.process (bytes.data(), bytes.size(), time);
        panel.setLearning (controller.isLearning());
        return result;
    }
};

void applyDraftCase (MidiEditFixture& app, std::string_view action)
{
    using reloaded::app::uiText;
    const bool paired = action == "paired-number";
    auto& map = app.controller.map();
    fixture (map, juce::var (-8.0), paired ? "cc_dec_inc" : "cc_value", "inputGain", paired ? 79 : 255);
    app.controller.rebuild();
    app.panel.selectRoute (0);
    drainLearnCallbacks();
    const auto before = map.toBytes();
    const auto old = map.routeAt (0);

    if (action == "live-target")
    {
        app.target().showEditor();
        juce::TextEditor* editor = nullptr;
        for (auto* child : app.target().getChildren())
            if (auto* label = dynamic_cast<juce::Label*> (child))
                editor = label->getCurrentTextEditor();
        check (editor != nullptr, "The editable target has no live editor");
        editor->setText ("outputGain", false);
        check (app.panel.form().target == "outputGain", "The draft did not include the live editor text");
    }
    else if (action == "selections" || action == "mode")
    {
        check (app.target().keyPressed (juce::KeyPress (juce::KeyPress::downKey)), "Cannot queue target selection");
        named<juce::ComboBox> (app.panel, uiText ("MIDI channel", "Canal MIDI")).setSelectedId (3, juce::sendNotificationAsync);
        if (action == "mode") app.mode ("cc_relative", juce::sendNotificationAsync);
    }
    else if (action == "typed-target" || action == "invalid-target")
        app.target().setText (action == "typed-target" ? "outputGain" : "unmappedTarget", juce::sendNotificationAsync);
    else if (paired)
        named<juce::Slider> (app.panel, uiText ("MIDI number 2", "Número MIDI 2")).setValue (80, juce::sendNotificationAsync);
    else
    {
        app.value().setText (action == "invalid-value" ? "bad value" : uiText ("-3.25", "−3,25"), true);
        if (action == "reverted-value")
        {
            drainLearnCallbacks();
            app.value().setText (old.value.toString(), true);
        }
    }

    auto& apply = button (app.panel, uiText ("Apply changes", "Aplicar alterações"));
    if (action == "live-target")
        apply.triggerClick(); // Command activation while the label's modal editor still has focus.
    else
        click (apply, false);
    drainLearnCallbacks();
    const auto saved = map.routeAt (0);
    check (map.numRoutes() == 1 && saved.routingID == old.routingID, "Apply changed row identity");
    if (action == "invalid-value" || action == "invalid-target")
    {
        check (map.toBytes() == before && app.status.isNotEmpty() && app.status != uiText ("Mapping saved.", "Mapeamento salvo."),
               "Apply accepted an invalid visible draft");
        return;
    }

    check (saved.raw.getChildWithName ("futureRouteNode").isEquivalentTo (old.raw.getChildWithName ("futureRouteNode"))
               && sameVariant (saved.raw["futureFlag"], old.raw["futureFlag"]), "Apply discarded future fields");
    if (action == "selections" || action == "mode")
        check (saved.target == "outputGain" && saved.midiChannel == 2, "Apply lost the pending destination or channel");
    if (action == "mode")
        check (saved.type == "cc_relative" && saved.data2 == 0, "Apply lost the mode or kept its incompatible sentinel");
    if (action == "typed-target" || action == "live-target")
        check (saved.target == "outputGain", "Apply lost the typed destination");
    if (paired)
        check (saved.data2 == 80 && saved.data1 == 74, "Apply lost the pending second MIDI number");
    if (action == "value")
    {
        check (saved.value.toString() == "-3.25", "Apply lost the queued localized value");
        check (app.preset.setValue ("/parameters:inputGain", 0.0).wasOk(), "Cannot prepare gain fixture");
        check (app.send (0xbf, 74, 127, 1000).parametersChanged == 1
               && app.preset.getValue ("/parameters:inputGain").toString().getDoubleValue() == -3.25,
               "The committed value did not reach the parameter");
    }
    else
        check (sameVariant (saved.value, old.value), "Apply reinterpreted an unchanged stored value");
}

void applyUnresolvedPreset (MidiEditFixture& app, std::string_view)
{
    using reloaded::app::NativeMidiController;
    using reloaded::app::uiText;
    const auto key = NativeMidiController::keyText (*app.controller.presets().keyForFile (app.defaultPreset));
    auto& map = app.controller.map();
    fixture (map, juce::var ("1"), "cc_preset", key, 255);
    auto state = app.controller.stateForSave();
    juce::ValueTree foreign ("route");
    foreign.setProperty ("id", juce::int64 (map.routeAt (0).routingID), nullptr);
    state.getChildWithName ("unresolvedPresets").appendChild (foreign, nullptr);
    check (app.controller.initialize (app.presetRoot, {app.defaultPreset}, state).wasOk(), "Cannot restore an unresolved preset mapping");
    app.panel.targetsForType = [&] (const juce::String&) { return std::vector<Panel::Choice> {{key, "Default"}}; };
    app.panel.unresolvedPreset = [&] (const Route& row) { return app.controller.isUnresolvedPreset (row); };
    app.panel.selectRoute (0);
    drainLearnCallbacks();
    check (app.target().getSelectedId() == 0 && app.controller.isUnresolvedPreset (map.routeAt (0)),
           "The recovered mapping did not display as unresolved");
    auto& apply = button (app.panel, uiText ("Apply changes", "Aplicar alterações"));
    named<juce::ComboBox> (app.panel, uiText ("MIDI channel", "Canal MIDI")).setSelectedId (3, juce::sendNotificationAsync);
    click (apply, false);
    drainLearnCallbacks();
    check (map.routeAt (0).target == key && map.routeAt (0).midiChannel == 2 && app.controller.isUnresolvedPreset (map.routeAt (0)),
           "An unrelated edit resolved or rewrote the foreign preset");
    app.mode ("pc_preset", juce::sendNotificationAsync);
    click (apply, false);
    drainLearnCallbacks();
    check (map.routeAt (0).type == "pc_preset" && app.controller.isUnresolvedPreset (map.routeAt (0))
               && app.target().getSelectedId() == 0, "Changing the mode chose a local preset without user input");
    app.target().setSelectedId (1, juce::sendNotificationAsync);
    click (apply, false);
    drainLearnCallbacks();
    check (map.routeAt (0).target == key && !app.controller.isUnresolvedPreset (map.routeAt (0)),
           "An explicit local preset choice with the same ID did not resolve the mapping");
}

void relearnRouteCase (MidiEditFixture& app, std::string_view action)
{
    using reloaded::app::NativeMidiController;
    auto& map = app.controller.map();
    fixture (map, action == "same-target" ? juce::var ("  -8.0  ") : juce::var (-8.0), "cc_value", "inputGain", 255);
    auto original = map.routeAt (0);
    Route unrelated;
    unrelated.type = "cc_absolute";
    unrelated.target = "outputGain";
    unrelated.midiChannel = 1;
    unrelated.data1 = 12;
    check (map.appendRoute (300, unrelated).wasOk(), "Cannot seed unrelated route");
    if (action == "full")
    {
        for (int i = 0; i < 98; ++i)
        {
            unrelated.data1 = i;
            check (map.appendRoute (400 + i, unrelated).wasOk(), "Cannot fill the map");
        }
    }
    if (action == "conflict")
    {
        Route conflict;
        conflict.type = "cc_preset";
        conflict.target = NativeMidiController::keyText (*app.controller.presets().keyForFile (app.defaultPreset));
        conflict.midiChannel = 3;
        conflict.data1 = 82;
        check (map.appendRoute (301, conflict).wasOk(), "Cannot seed preset conflict");
        auto tree = map.mapTree();
        tree.getChildWithName ("listElements").moveChild (2, 0, nullptr);
        check (map.copyFromTree (tree).wasOk(), "Cannot place the conflict before the selection");
    }
    if (action == "duplicate-id")
    {
        auto tree = map.mapTree();
        tree.getChildWithName ("listElements").getChild (1).setProperty ("routingID", juce::int64 (original.routingID), nullptr);
        check (map.copyFromTree (tree).wasOk(), "Cannot seed the duplicate identity");
    }
    app.controller.rebuild();
    const int selected = action == "conflict" ? 1 : 0;
    const int count = map.numRoutes();
    const auto before = map.toBytes();
    const auto other = map.routeAt (selected + 1).raw;
    if (action == "new")
    {
        app.panel.beginNew();
        app.mode ("cc_value");
        app.target().setSelectedId (2, juce::sendNotificationSync);
        app.value().setText ("-8", true);
    }
    else
    {
        app.panel.selectRoute (selected);
        if (action != "same-target")
            app.target().setSelectedId (2, juce::sendNotificationAsync);
    }
    app.learn();
    drainLearnCallbacks();
    if (action == "duplicate-id")
    {
        check (app.armed.failed() && !app.controller.isLearning() && map.toBytes() == before,
               "An ambiguous selected ID armed Learn");
        return;
    }
    check (app.armed.wasOk() && app.controller.isLearning(), app.armed.getErrorMessage());
    check (!app.send (0xb3, 82, 127, 1000).learned, "The pedal learned before its release");
    if (action == "cancel" || action == "import")
    {
        if (action == "cancel")
            app.cancel();
        else
        {
            const auto packet = app.controller.exportMappings();
            check (app.controller.importMappings (packet.getData(), packet.getSize()).wasOk(), "Cannot restore the map while learning");
        }
        check (!app.send (0xb3, 82, 0, 1100).learned && map.toBytes() == before,
               "Cancel or import changed the selected binding");
        return;
    }

    const auto learned = app.send (0xb3, 82, 0, 1100);
    check (learned.learned && learned.error.isEmpty(), "Did not persist the learned binding: " + learned.error);
    const bool added = action == "new";
    const auto expectedIndex = added ? count : 0;
    check (learned.learnedIndex == expectedIndex
               && map.numRoutes() == count + (added ? 1 : action == "conflict" ? -1 : 0),
           "Learn added or selected the wrong row");
    const auto replacement = map.routeAt (expectedIndex);
    if (!added)
    {
        check (replacement.routingID == original.routingID && sameVariant (replacement.value, original.value)
                   && sameVariant (replacement.raw["futureFlag"], original.raw["futureFlag"])
                   && replacement.raw.getChildWithName ("futureRouteNode").isEquivalentTo (original.raw.getChildWithName ("futureRouteNode")),
               "Relearning rewrote the selected identity, stored value or metadata");
    }
    check (map.routeAt (1).raw.isEquivalentTo (other), "An unrelated mapping changed");
    check (replacement.data1 == 82 && replacement.midiChannel == 3, "Learn stored the wrong event");

    const auto packet = app.controller.exportMappings();
    NativeMidiController reopened (app.catalog, app.preset);
    check (reopened.initialize (app.presetRoot, {app.defaultPreset}).wasOk(), "Cannot initialize reopened session");
    check (reopened.importMappings (packet.getData(), packet.getSize()).wasOk(), "Cannot reopen the learned maps");
    check (app.preset.setValue ("/parameters:inputGain", 0.0).wasOk()
               && app.preset.setValue ("/parameters:outputGain", 0.0).wasOk(), "Cannot arm replay fixture");
    const std::array<std::uint8_t,3> oldEvent {0xbf, 74, 127}, newEvent {0xb3, 82, 127};
    check (reopened.process (oldEvent.data(), oldEvent.size(), 2000).parametersChanged == (added ? 1u : 0u),
           "The former MIDI binding still acts after reopening");
    check (reopened.process (newEvent.data(), newEvent.size(), 2100).parametersChanged == 1, "The learned event did not play after reopening");
    const auto path = action == "same-target" ? "/parameters:inputGain" : "/parameters:outputGain";
    check (app.preset.getValue (path).toString().getDoubleValue() == -8.0, "The reopened event controlled the wrong destination or value");
}

void rearmCase (MidiEditFixture& app, std::string_view action)
{
    const bool note = action == "note-off" || action == "note-zero";
    const std::uint8_t press = note ? 0x92 : 0xb2;
    const std::uint8_t oldRelease = action == "note-off" ? 0x82 : press;
    const bool releaseInactive = action == "cc-release-inactive";
    const bool queuedBeforeArm = action == "queued-before-arm";
    const bool mapped = action == "dispatch-old-release";
    const auto arm = [&] (int target)
    {
        app.panel.beginNew();
        app.mode (note ? "note_gate" : "cc_gate");
        app.target().setSelectedId (target, juce::sendNotificationSync);
        app.learn();
        check (app.armed.wasOk() && app.controller.isLearning(), app.armed.getErrorMessage());
    };
    if (action == "cc-zero-first")
    {
        arm (4);
        check (!app.send (press, 74, 0, 1000).learned, "A leading zero alone learned");
        check (app.send (press, 74, 127, 1100).learned, "A fresh zero-first CC gesture stopped working");
        return;
    }
    if (action == "edit-invalid-zero")
    {
        fixture (app.controller.map(), juce::var (0.0));
        app.controller.rebuild();
        app.panel.selectRoute (0);
        app.learn();
        check (app.armed.wasOk() && app.controller.isLearning(), app.armed.getErrorMessage());
        app.value().setText ("invalid", true);
        drainLearnCallbacks();
        check (!app.controller.isLearning(), "Invalid text looked like the stored numeric zero and left Learn active");
        return;
    }
    if (mapped)
    {
        fixture (app.controller.map(), juce::var{}, "cc_gate", "gateActive", 127);
        const juce::NamedValueSet channel {{ "midiChannel", 2 }};
        check (app.controller.map().patchRouteAt (0, channel).wasOk(), "Cannot seed mapped pedal");
        check (app.preset.setValue ("/parameters:gateActive", false).wasOk(), "Cannot reset gate");
        app.controller.rebuild();
    }
    arm (3);
    if (!queuedBeforeArm)
        check (!app.send (press, 74, 127, 1000).learned, "First down should wait for an up");
    if (mapped)
        check (bool (app.preset.getValue ("/parameters:gateActive")), "The existing pedal did not open the gate");
    app.cancel();
    if (releaseInactive)
        check (!app.send (oldRelease, 74, 0, 1030).learned, "A release while cancelled learned");
    if (queuedBeforeArm)
        app.capturedFrom = 1045.0;
    arm (4);
    if (queuedBeforeArm)
        check (!app.send (press, 74, 127, 1040).learned, "A down captured before arming learned");

    const std::uint8_t freshPress = action == "cc-other-channel" ? 0xb6 : press;
    const std::uint8_t freshNumber = action == "cc-same" || action == "cc-other-channel" || releaseInactive ? 74 : 75;
    if (note)
        check (!app.send (freshPress, freshNumber, 127, 1040).learned, "A fresh note learned without up");
    if (!releaseInactive)
        check (!app.send (oldRelease, 74, 0, 1050).learned && app.controller.isLearning(),
               "An old released gesture completed the rearmed lesson");
    if (mapped)
        check (!bool (app.preset.getValue ("/parameters:gateActive")), "The old release did not reach an existing route");
    if (!note)
        check (!app.send (freshPress, freshNumber, 127, 1070).learned, "A stale zero paired with the fresh press");
    const auto final = app.send (freshPress, freshNumber, 0, 1100);
    check (final.learned && final.error.isEmpty(), "A complete fresh gesture did not learn");
    const auto row = app.controller.map().routeAt (final.learnedIndex);
    check (row.target == "drive1Active" && row.data1 == freshNumber && row.midiChannel == (freshPress & 15),
           "The rearmed lesson bound a different gesture");
}

int runMappingEdits (const juce::File& resources, const juce::File& output)
{
    using namespace reloaded::app;
    juce::ScopedJuceInitialiser_GUI gui;
    reloaded::contracts::ParameterCatalog catalog;
    check (catalog.load (resources.getChildFile ("models")).wasOk(), "Could not load the parameter catalog");
    juce::Array<juce::var> cases;
    int passed = 0;
    for (const auto language : {UiLanguage::english, UiLanguage::portuguese})
    {
        setUiLanguage (language);
        const auto runGroup = [&] (const char* group, auto scenario, std::initializer_list<const char*> actions)
        {
            for (const auto* action : actions)
            {
                auto result = std::make_unique<juce::DynamicObject>();
                result->setProperty ("language", language == UiLanguage::english ? "en" : "pt");
                result->setProperty ("group", group);
                result->setProperty ("case", action);
                try
                {
                    MidiEditFixture app (catalog, resources.getChildFile ("presets"));
                    scenario (app, action);
                    result->setProperty ("passed", true);
                    ++passed;
                }
                catch (const std::exception& error)
                {
                    result->setProperty ("passed", false);
                    result->setProperty ("failure", utf8 (error.what()));
                    std::cerr << group << '/' << action << ": " << error.what() << '\n';
                }
                cases.add (juce::var (result.release()));
            }
        };
        runGroup ("apply", applyDraftCase, {"selections", "mode", "value", "invalid-value", "reverted-value",
                                           "typed-target", "live-target", "invalid-target", "paired-number"});
        runGroup ("apply", applyUnresolvedPreset, {"same-id-preset"});
        runGroup ("relearn", relearnRouteCase, {"retarget", "same-target", "conflict", "full", "cancel", "import", "duplicate-id", "new"});
        runGroup ("rearm", rearmCase, {"cc-other", "cc-same", "cc-other-channel", "cc-release-inactive", "note-off",
                                      "note-zero", "cc-zero-first", "dispatch-old-release", "edit-invalid-zero", "queued-before-arm"});
    }
    juce::DynamicObject::Ptr report = new juce::DynamicObject;
    report->setProperty ("cases", cases);
    report->setProperty ("passed", passed);
    report->setProperty ("physical_devices_opened", false);
    check (output.getParentDirectory().createDirectory().wasOk(), "Could not create MIDI evidence directory");
    check (output.replaceWithText (juce::JSON::toString (juce::var (report.get()), true) + "\n"), "Could not write MIDI evidence");
    std::cout << passed << '/' << cases.size() << " MIDI editing and learning cases passed\n";
    return passed == cases.size() ? 0 : 1;
}
} // namespace

int main (int argc, char** argv)
{
    if (argc == 4 && juce::String (argv[1]) == "--mapping-edits")
    {
        try { return runMappingEdits (juce::File (utf8 (argv[2])), juce::File (utf8 (argv[3]))); }
        catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
    }
    if (argc == 4 && juce::String (argv[1]) == "--queued-learn")
    {
        try { return runQueuedLearn (juce::File (utf8 (argv[2])), juce::File (utf8 (argv[3]))); }
        catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
    }
    if (argc != 2) {std::cerr << "Usage: MidiMappingsPanelTests output-directory\n";return 2;}
    unsigned checks = 0;
    const auto output = juce::File::getCurrentWorkingDirectory().getChildFile (utf8 (argv[1]));
    const auto require = [&] (bool pass, const juce::String& message)
    {++checks;if(!pass)throw std::runtime_error(message.toStdString());};
    try
    {
        juce::ScopedJuceInitialiser_GUI gui;
        reloaded::app::useBrazilianPortuguese();
        require (output.createDirectory().wasOk(), "Create private panel evidence directory");
        const auto snapshot = [&] (Panel& panel, const juce::String& name)
        {
            pump();
            juce::Image image (juce::Image::ARGB,panel.getWidth(),panel.getHeight(),true);
            juce::Graphics graphics(image);graphics.fillAll(juce::Colour(0xff18242c));panel.paintEntireComponent(graphics,true);
            const auto stream=output.getChildFile(name+".png").createOutputStream();
            require(stream!=nullptr&&stream->truncate().wasOk()&&juce::PNGImageFormat().writeImageToStream(image,*stream),"Write local panel snapshot");
        };
        Document document;juce::ValueTree empty("midiMap");empty.appendChild(juce::ValueTree("subModels"),nullptr);
        require(document.copyFromTree(empty).wasOk(),"Initialize routing document");
        Panel panel(document);MockHost host;host.attach(panel);panel.setSize(1060,590);panel.setVisible(true);
        auto& mode=named<juce::ComboBox>(panel,"Modo MIDI");auto& target=named<juce::ComboBox>(panel,"Destino MIDI");
        auto& channel=named<juce::ComboBox>(panel,"Canal MIDI");auto& first=named<juce::Slider>(panel,utf8("Número MIDI 1"));
        auto& second=named<juce::Slider>(panel,utf8("Número MIDI 2"));auto& value=named<juce::TextEditor>(panel,"Valor MIDI");
        auto& apply=button(panel,"Adicionar");
        const char* labels[]{"CC absoluto","CC relativo","CC alternar","CC diminuir/aumentar","CC momentâneo","CC definir valor","CC preset","CC preset anterior/próximo","CC ação",
            "Nota alternar","Nota diminuir/aumentar","Nota momentâneo","Nota definir valor","Nota preset","Nota preset anterior/próximo","Nota ação",
            "Programa alternar","Programa diminuir/aumentar","Programa definir valor","Programa preset","Programa preset anterior/próximo","Programa ação"};
        const auto& types=reloaded::midi::storage::midiTypes();
        require(mode.getNumItems()==22&&types.size()==22,"Original 22 mode choices missing");
        for(int i=0;i<22;++i)
        {
            require(mode.getItemText(i)==utf8(labels[i]),"Portuguese label mismatch: "+types[std::size_t(i)].id);
            mode.setSelectedId(i+1,juce::sendNotificationSync);pump();
            const auto& id=types[std::size_t(i)].id;
            require(panel.form().type==id,"Real combo did not select original type ID");
            require(second.isEnabled()==id.endsWith("dec_inc"),"Second-number control enabled for wrong mode");
            require(value.isEnabled()==(id.endsWith("_value")||id.endsWith("preset_inc")),"Value control enabled for wrong mode");
            require(target.isEnabled()==(types[std::size_t(i)].targetKind!=reloaded::midi::storage::TargetKind::presetStep),"Target enablement mismatch");
        }
        require(channel.getNumItems()==16&&channel.getItemText(0)=="1"&&channel.getItemText(15)=="16","Visible channel range is not 1..16");
        require(table(panel).getHeader().getColumnName(5)==utf8("Nº 1")&&table(panel).getHeader().getColumnName(6)==utf8("Nº 2"),"Table accents are not UTF8");
        click(button(panel,"Novo"));selectType(panel,"cc_value");target.setSelectedId(1,juce::sendNotificationSync);
        channel.setSelectedId(16,juce::sendNotificationSync);first.setValue(74,juce::sendNotificationSync);value.setText("0.375",true);pump();
        require(panel.form().target=="inputGain"&&panel.form().midiChannel==15,"Visible target/channel did not preserve original IDs");
        snapshot(panel,"01-new-value-route");click(apply);
        require(document.numRoutes()==1&&document.routeAt(0).value.isDouble()&&double(document.routeAt(0).value)==.375,"Real Add button did not parse/store value");
        require(document.routeAt(0).data1==74&&document.routeAt(0).midiChannel==15&&host.changed==1&&host.savedIndex==0&&host.targetSaved,"Add did not notify host or preserve selected fields");
        const auto routingID=document.routeAt(0).routingID;
        channel.setSelectedId(1,juce::sendNotificationSync);target.setSelectedId(2,juce::sendNotificationSync);click(apply);
        require(document.routeAt(0).routingID==routingID&&document.routeAt(0).target=="drive1Gain"&&document.routeAt(0).midiChannel==0,"Edit changed ID or lost target/channel");
        require(host.changed==2&&host.targetSaved,"Target edit did not notify reassociation");
        click(button(panel,"Aprender evento"));
        require(host.learning&&host.learns==1&&host.learnedIndex==0&&host.learned.target=="drive1Gain","Learn did not receive selected route/form");
        const auto beforeLanguage = document.toBytes();
        const auto beforeLanguageForm = panel.form();
        const auto cancellationsBeforeLanguage = host.cancellations;
        reloaded::app::setUiLanguage (reloaded::app::UiLanguage::english);
        panel.refreshLanguage();
        pump();
        require(mode.getText()=="CC set value"&&table(panel).getHeader().getColumnName(3)=="Target",
                "Language switch did not update MIDI mode and column captions");
        require(document.toBytes()==beforeLanguage&&panel.form().type==beforeLanguageForm.type
            &&panel.form().target==beforeLanguageForm.target&&panel.form().value==beforeLanguageForm.value
            &&host.learning&&host.cancellations==cancellationsBeforeLanguage&&button(panel,"Cancel learning").isEnabled(),
            "Language switch changed the MIDI map, draft, or active learn operation");
        reloaded::app::useBrazilianPortuguese();
        panel.refreshLanguage();
        pump();
        require(document.toBytes()==beforeLanguage&&mode.getText()=="CC definir valor"&&host.learning,
                "Switching back did not preserve the selected mapping and learn operation");
        const auto cancels=host.cancellations;channel.setSelectedId(2,juce::sendNotificationSync);pump();
        require(!host.learning&&host.cancellations>cancels&&!button(panel,"Cancelar aprendizado").isEnabled(),"Editing channel did not cancel learning");
        click(button(panel,"Aprender evento"));value.setText("0.5",true);pump();
        require(!host.learning,"Editing text value did not cancel learning");
        click(button(panel,"Aprender evento"));click(button(panel,"Cancelar aprendizado"));require(!host.learning,"Cancel learning button did not call host");
        const auto editCancelsLearn = [&] (const std::function<void()>& edit, const char* description)
        {
            click(button(panel,"Aprender evento"));const auto before=host.cancellations;edit();pump();
            require(!host.learning&&host.cancellations>before,description);
        };
        editCancelsLearn([&]{target.setSelectedId(3,juce::sendNotificationSync);},"Editing target did not cancel learning");
        editCancelsLearn([&]{first.setValue(75,juce::sendNotificationSync);},"Editing first number did not cancel learning");
        editCancelsLearn([&]{selectType(panel,"cc_dec_inc");},"Editing mode did not cancel learning");
        editCancelsLearn([&]{second.setValue(127,juce::sendNotificationSync);},"Editing second number did not cancel learning");
        editCancelsLearn([&]{click(button(panel,"Ativo"));},"Editing enabled state did not cancel learning");
        editCancelsLearn([&]{click(button(panel,"Novo"));},"New-route button did not cancel learning");
        table(panel).selectRow(0);pump();
        click(button(panel,"Importar MIDI"));click(button(panel,"Exportar MIDI"));require(host.imports==1&&host.exports==1,"Import/export buttons did not call host");
        snapshot(panel,"02-editing-route");
        value.setText("invalid",true);pump();const auto unchanged=document.toBytes();click(apply);
        require(document.toBytes()==unchanged&&host.status==utf8("Valor inválido para este teste."),"Invalid parsed value changed stored data");
        click(button(panel,"Remover"));require(document.numRoutes()==0&&host.changed==3&&apply.getButtonText()=="Adicionar","Remove did not clear selection/state");

        juce::Array<juce::var> variants {juce::var(37),juce::var(juce::int64(0x123456789abc)),juce::var(true),juce::var(.375),juce::var("000.375")};
        const unsigned char opaque[]{0,255,42};variants.add(juce::var(opaque,sizeof opaque));
        juce::Array<juce::var> nested {juce::var(1),juce::var("future")};variants.add(juce::var(nested));variants.add(juce::var{});
        juce::Array<juce::var> testedKinds;
        for(const auto& originalValue:variants)
        {
            Document preserved;fixture(preserved,originalValue);
            Panel editing(preserved);MockHost owner;owner.attach(editing);editing.setVisible(true);table(editing).selectRow(0);pump();
            const auto before=preserved.routeAt(0).raw;
            auto& editChannel=named<juce::ComboBox>(editing,"Canal MIDI");editChannel.setSelectedId(3,juce::sendNotificationSync);pump();
            click(button(editing,utf8("Aplicar alterações")));
            const auto after=preserved.routeAt(0).raw;
            require(preserved.routeAt(0).midiChannel==2&&after.getProperty("midiChannel").isString(),"Editing channel lost original field kind");
            require(sameVariant(after.getProperty("value"),before.getProperty("value")),"Unedited value variant changed: "+kind(originalValue));
            require(after.getProperty("futureFlag").isInt64()&&sameVariant(after.getProperty("futureFlag"),before.getProperty("futureFlag"))
                &&after.getChildWithName("futureRouteNode").isEquivalentTo(before.getChildWithName("futureRouteNode")),"Unknown route metadata lost: "+kind(originalValue));
            require(owner.parseCalls==0&&!owner.targetSaved,"Unrelated edit reparsed value or reassociated target");testedKinds.add(kind(originalValue));
        }
        Document foreign;fixture(foreign,juce::var(juce::int64(123)),"cc_preset",MockHost::foreignKey,255);
        Panel imported(foreign);MockHost importedHost;importedHost.attach(imported);imported.setVisible(true);table(imported).selectRow(0);pump();
        auto& foreignTarget=named<juce::ComboBox>(imported,"Destino MIDI");
        require(foreignTarget.getText().contains(utf8("Preset não identificado"))&&foreignTarget.getSelectedId()==0,"Foreign preset ID is not visibly unresolved");
        snapshot(imported,"03-unresolved-foreign-preset");
        named<juce::ComboBox>(imported,"Canal MIDI").setSelectedId(5,juce::sendNotificationSync);pump();click(button(imported,utf8("Aplicar alterações")));
        require(foreign.routeAt(0).target==MockHost::foreignKey&&!importedHost.targetSaved,"Unrelated edit silently reassociated foreign preset ID");
        require(foreign.routeAt(0).data2==255&&foreign.routeAt(0).raw.getProperty("value").isInt64(),"Unrelated foreign-row edit lost sentinel or variant kind");
        foreignTarget.setSelectedId(1,juce::sendNotificationSync);pump();click(button(imported,utf8("Aplicar alterações")));
        require(foreign.routeAt(0).target=="42"&&importedHost.targetSaved,"Explicit preset choice did not request reassociation");
        selectType(imported,"cc_relative");foreignTarget.setSelectedId(1,juce::sendNotificationSync);pump();click(button(imported,utf8("Aplicar alterações")));
        require(foreign.routeAt(0).type=="cc_relative"&&foreign.routeAt(0).data2==0,"Explicit single-message mode change retained learned sentinel255");
        Document paired;fixture(paired,juce::var(0),"cc_toggle","gateActive",255);
        Panel pairedPanel(paired);MockHost pairedHost;pairedHost.attach(pairedPanel);pairedPanel.setVisible(true);table(pairedPanel).selectRow(0);pump();
        selectType(pairedPanel,"cc_dec_inc");click(button(pairedPanel,utf8("Aplicar alterações")));
        require(paired.routeAt(0).type=="cc_dec_inc"&&paired.routeAt(0).data2>=0&&paired.routeAt(0).data2<=127,
            "Explicit paired-mode change shows a valid second number but commits stale learned sentinel255");
        imported.editTarget("gateActive");require(imported.form().target=="gateActive","Context target ID changed to display name");
        selectType(imported,"pc_action");auto& actionTarget=named<juce::ComboBox>(imported,"Destino MIDI");actionTarget.setSelectedId(1,juce::sendNotificationSync);
        require(imported.form().target=="tapTempo","Action display label replaced original action ID");
        selectType(imported,"note_preset_inc");require(!actionTarget.isEnabled()&&named<juce::TextEditor>(imported,"Valor MIDI").getText()=="1","Preset increment default/target state");
        juce::DynamicObject::Ptr report=new juce::DynamicObject();report->setProperty("passed",true);report->setProperty("checks",int(checks));
        report->setProperty("portuguese_mode_labels",22);report->setProperty("preserved_value_variants",testedKinds);
        report->setProperty("language_switch_preserved_midi_form_and_learning",true);
        report->setProperty("real_controls","ComboBox, Slider, TextEditor, TableListBox selection and Button mouseDown/mouseUp");
        report->setProperty("screenshots",juce::Array<juce::var>{"01-new-value-route.png","02-editing-route.png","03-unresolved-foreign-preset.png"});
        report->setProperty("audio_or_midi_devices_opened",false);report->setProperty("native_peer_window_shown",false);
        const auto json=juce::JSON::toString(juce::var(report.get()),true);
        require(output.getChildFile("result.json").replaceWithText(json+"\n"),"Write panel test report");std::cout<<json<<'\n';
    }
    catch(const std::exception& error)
    {
        juce::DynamicObject::Ptr report=new juce::DynamicObject();report->setProperty("passed",false);report->setProperty("checks_before_failure",int(checks));report->setProperty("failure",utf8(error.what()));
        const auto json=juce::JSON::toString(juce::var(report.get()),true);output.getChildFile("result.json").replaceWithText(json+"\n");std::cerr<<json<<'\n';return 1;
    }
}
