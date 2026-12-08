// Reluctant Astronaut Acoustics - Acoustics Measure (measurement app + Hi-Fi player).
#include "MainComponent.h"

namespace ra {

// Menu-bar icon: switches the Hi-Fi player between profiles without opening the window.
class MenuBarIcon : public juce::SystemTrayIconComponent
{
public:
    MenuBarIcon (MainComponent& m, std::function<void()> showWindow, std::function<void()> quit)
        : main (m), show (std::move (showWindow)), quitApp (std::move (quit))
    {
        update();
        main.onListenModeChanged = [this] { update(); };
    }
    ~MenuBarIcon() override { main.onListenModeChanged = nullptr; }

    void update()
    {
        const bool on = main.isHiFiRunning() && main.getListenMode() != ListenMode::Bypass;
        juce::Image img (juce::Image::ARGB, 44, 44, true);
        {
            juce::Graphics g (img);
            g.setColour (juce::Colours::black);
            g.drawEllipse (6.0f, 6.0f, 32.0f, 32.0f, 3.5f);       // ring = speaker
            if (on) g.fillEllipse (15.0f, 15.0f, 14.0f, 14.0f); // filled centre = correction running
            else g.drawEllipse (16.0f, 16.0f, 12.0f, 12.0f, 3.0f);
        }
        setIconImage (img, img);
        setIconTooltip ("Reluctant Astronaut Acoustics");
    }

    void mouseDown (const juce::MouseEvent&) override
    {
        juce::PopupMenu m;
        const auto cur = main.isHiFiRunning() ? main.getListenMode() : ListenMode::Off;
        m.addSectionHeader ("Reluctant Astronaut Acoustics");
        auto mode = [this] (ListenMode lm) { return [this, lm] { main.setListenMode (lm); update(); }; };
        m.addItem ("Hi-Fi - Philips", true, cur == ListenMode::HiFiPhilips, mode (ListenMode::HiFiPhilips));
        m.addItem ("Studio - KRK", true, cur == ListenMode::StudioKrk, mode (ListenMode::StudioKrk));
        m.addItem ("Headphones - NDH 30", true, cur == ListenMode::Headphones, mode (ListenMode::Headphones));
        m.addItem ("Bypass", true, cur == ListenMode::Bypass, mode (ListenMode::Bypass));
        m.addItem ("Off (stop Hi-Fi player)", true, cur == ListenMode::Off, mode (ListenMode::Off));
        m.addSeparator();
        m.addItem ("Open window", [this] { show(); });
        m.addItem ("Quit", [this] { quitApp(); });
       #if JUCE_MAC
        showDropdownMenu (m);
       #else
        m.showMenuAsync ({});
       #endif
    }

private:
    MainComponent& main;
    std::function<void()> show, quitApp;
};

class MainWindow : public juce::DocumentWindow
{
public:
    MainWindow (const juce::String& name, MainComponent* content)
        : DocumentWindow (name, obp::colours::background, DocumentWindow::allButtons)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (content, true);
        setResizable (true, true);
        setResizeLimits (980, 680, 2400, 1600);
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
    }
    // Closing the window keeps the app (and the Hi-Fi player) running in the menu bar.
    void closeButtonPressed() override
    {
        auto* m = dynamic_cast<MainComponent*> (getContentComponent());
        if (m != nullptr && m->isHiFiRunning()) setVisible (false);
        else juce::JUCEApplication::getInstance()->systemRequestedQuit();
    }
};

} // namespace ra

class AcousticsMeasureApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise (const juce::String& args) override
    {
        auto* content = new ra::MainComponent();
        if (args.contains ("--snapshot"))   // design review: render every tab to PNG and quit
        {
            const juce::File dir (args.fromFirstOccurrenceOf ("--snapshot", false, false).trim().unquoted());
            std::unique_ptr<ra::MainComponent> owner (content);
            content->setSize (1100, 760);
            auto& tabs = *content->findChildWithID ("tabs");
            for (int i = 0; i < dynamic_cast<juce::TabbedComponent&> (tabs).getNumTabs(); ++i)
            {
                dynamic_cast<juce::TabbedComponent&> (tabs).setCurrentTabIndex (i);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
                auto img = content->createComponentSnapshot (content->getLocalBounds(), true, 1.5f);
                juce::FileOutputStream os (dir.getChildFile ("acoustics-measure-" + juce::String (i + 1) + ".png"));
                os.setPosition (0); os.truncate();
                juce::PNGImageFormat().writeImageToStream (img, os);
            }
            owner.reset();
            quit();
            return;
        }
        window = std::make_unique<ra::MainWindow> ("Acoustics Measure - Reluctant Astronaut Acoustics", content);
        tray = std::make_unique<ra::MenuBarIcon> (*content,
            [this] { window->setVisible (true); window->toFront (true); },
            [this] { systemRequestedQuit(); });
    }
    void shutdown() override { tray.reset(); window.reset(); }
    void systemRequestedQuit() override { quit(); }
    void anotherInstanceStarted (const juce::String&) override { if (window) { window->setVisible (true); window->toFront (true); } }

private:
    std::unique_ptr<ra::MainWindow> window;
    std::unique_ptr<ra::MenuBarIcon> tray;
};

START_JUCE_APPLICATION (AcousticsMeasureApp)
