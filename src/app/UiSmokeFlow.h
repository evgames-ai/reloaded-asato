#pragma once

// Internal callback/render integration checks. No OS input or AX automation.
#include <functional>
#include <cstdio>
#include <utility>
#include <vector>

namespace reloaded::app {
inline juce::String uiSmokeFlowMode()
{
    const auto args=juce::JUCEApplicationBase::getCommandLineParameterArray();
    const int index=args.indexOf("--ui-smoke-flow");
    return index>=0&&index+1<args.size()?args[index+1]:juce::String{};
}

inline bool isPackagePreview()
{
    return uiSmokeFlowMode()=="package-preview";
}

inline bool isPackageAudioValidation()
{
    const auto mode=uiSmokeFlowMode();
    return mode=="package-audio"||mode=="package-restore";
}

inline bool useBundledSmokePresets()
{
    return isPackagePreview()||isPackageAudioValidation();
}

inline juce::Result validateUiSmokeFlowOptions(bool smoke,const juce::File& data)
{
    const auto args=juce::JUCEApplicationBase::getCommandLineParameterArray();
    int count=0;for(const auto& arg:args)if(arg=="--ui-smoke-flow")++count;
    if(count==0)return juce::Result::ok();
    const auto mode=uiSmokeFlowMode();
    if(count!=1||!smoke||data==juce::File{}||(mode!="exercise"&&mode!="restore"&&!useBundledSmokePresets())
       ||args.contains("--preset")||args.contains("--section"))
        return juce::Result::fail("UI flow requires --ui-smoke, one private data directory, a supported flow, and no preset/section override.");
    if(data.getChildFile("flow-"+mode+".json").exists())
        return juce::Result::fail("Retained UI flow result exists; unchanged retry refused.");
    return juce::Result::ok();
}

inline juce::Result prepareUiSmokeFlowPresets(const contracts::ParameterCatalog& catalog,
                                             const juce::File& data,const juce::String& mode)
{
    const auto library=data.getChildFile("presets");
    const juce::StringArray files{"000 Teste A.xml","001 Teste B.xml","Default.xml"};
    if(mode=="restore"){
        if(!library.isDirectory()||library.isSymbolicLink()
           ||library.findChildFiles(juce::File::findFilesAndDirectories,false).size()!=3)
            return juce::Result::fail("Private fixture library changed");
        for(const auto& name:files)
            if(!library.getChildFile(name).existsAsFile()||library.getChildFile(name).isSymbolicLink())
                return juce::Result::fail("Private fixture missing or linked");
        return juce::Result::ok();
    }
    if(library.exists())return juce::Result::fail("Private fixture directory already exists");
    const auto directory=library.createDirectory();if(directory.failed())return directory;
    for(int index=0;index<3;++index){
        contracts::PresetDocument fixture;
        auto result=fixture.createDefaults(catalog);if(result.failed())return result;
        auto tree=fixture.tree();
        tree.setProperty("name",index==1?"001 Teste B":"000 Teste A",nullptr);
        std::function<void(juce::ValueTree)> clearExternalIR=[&](juce::ValueTree node){
            for(int i=0;i<node.getNumProperties();++i){const auto name=node.getPropertyName(i);
                if(name.toString().endsWith("ChosenIRFilePath"))node.setProperty(name,juce::String{},nullptr);}
            for(int i=0;i<node.getNumChildren();++i)clearExternalIR(node.getChild(i));
        };
        clearExternalIR(tree);
        result=fixture.copyFromTree(tree);if(result.failed())return result;
        result=fixture.setValue("selectedAmp",index==1?1:0);if(result.failed())return result;
        result=fixture.setValue("ampCabLinkedState",0);if(result.failed())return result;
        result=fixture.save(library.getChildFile(files[index]));if(result.failed())return result;
    }
    return juce::Result::ok();
}

class UiSmokeFlow final {
public:
    using Check=std::function<juce::Result()>;
    struct Step {juce::String name;Check action,verify;bool capture=true;};
    UiSmokeFlow(juce::File folder,juce::String phase,std::function<juce::var()> inspect)
        :data(std::move(folder)),mode(std::move(phase)),state(std::move(inspect)){}
    void add(juce::String name,Check action,Check verify,bool capture=true)
        {steps.push_back({std::move(name),std::move(action),std::move(verify),capture});}
    static juce::Result expect(bool condition,const juce::String& error)
        {return condition?juce::Result::ok():juce::Result::fail(error);}
    static juce::Result click(juce::Button* button)
    {
        if(!button||!button->isShowing()||!button->isEnabled())
            return juce::Result::fail("Requested widget is absent, hidden or disabled");
        button->triggerClick();
        return juce::Result::ok();
    }
    void advance(juce::Component& root,bool safeAudioEnvironment)
    {
        if(done)return;
        if(!safeAudioEnvironment){finish(false,"Smoke device/output invariant failed");return;}
        if(position==steps.size()){finish(true,{});return;}
        auto& step=steps[position];
        if(!pending){
            const auto result=step.action();
            if(result.failed()){finish(false,step.name+": "+result.getErrorMessage());return;}
            pending=true;settleTicks=3;return;
        }
        if(--settleTicks>0)return; // Fixed message-loop settling, never retry-to-pass.
        const auto result=step.verify();
        auto* entry=new juce::DynamicObject();
        entry->setProperty("step",step.name);entry->setProperty("state",state());
        entry->setProperty("passed",result.wasOk());entry->setProperty("error",result.getErrorMessage());
        if(step.capture){
            const auto file=data.getChildFile(mode+"-"+juce::String(int(position)).paddedLeft('0',2)+"-"+step.name+".png");
            if(file.exists()||file.isSymbolicLink()){delete entry;finish(false,"Retained capture exists");return;}
            juce::FileOutputStream stream(file);
            juce::PNGImageFormat png;
            const auto image=root.createComponentSnapshot(root.getLocalBounds(),true,1.f);
            if(!stream.openedOk()||!image.isValid()||!png.writeImageToStream(image,stream)){
                delete entry;finish(false,"Client snapshot write failed");return;
            }
            stream.flush();
            entry->setProperty("client_snapshot",file.getFileName());
            entry->setProperty("width",image.getWidth());entry->setProperty("height",image.getHeight());
        }
        records.add(juce::var(entry));
        if(result.failed()){finish(false,step.name+": "+result.getErrorMessage());return;}
        ++position;pending=false;
    }
private:
    juce::File data;juce::String mode;std::function<juce::var()> state;
    std::vector<Step> steps;juce::Array<juce::var> records;
    std::size_t position=0;int settleTicks=0;bool pending=false,done=false;
    void finish(bool passed,juce::String error)
    {
        done=true;
        auto* result=new juce::DynamicObject();juce::var value(result);
        result->setProperty("schema","OWN-internal-ui-callback-render-flow-v1");
        result->setProperty("mode",mode);result->setProperty("passed",passed);
        result->setProperty("completed_steps",int(position));result->setProperty("planned_steps",int(steps.size()));
        result->setProperty("steps",records);result->setProperty("error",error);
        result->setProperty("physical_input_AX_native_dialogs_hardware_tested",false);
        result->setProperty("capture_scope","MainComponent client rendering; native title/menu/dialog/compositor excluded");
        const auto file=data.getChildFile("flow-"+mode+".json");
        if(file.exists()||file.isSymbolicLink()||!file.replaceWithText(juce::JSON::toString(value)))passed=false;
        if(!passed)std::fputs(("UI flow failed: "+error+"\n").toRawUTF8(),stderr);
        if(auto* app=juce::JUCEApplication::getInstance()){
            app->setApplicationReturnValue(passed?0:1);app->quit();
        }
    }
};
}
