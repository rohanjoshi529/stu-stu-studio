// Runs the plug-in tests (the whole plug-in, driven like a DAW would) and returns a
// non-zero exit code if any failed, so GitHub Actions marks the build red.
// Optional argument: a test name to run only that one, e.g. "CPU".
#include <juce_gui_basics/juce_gui_basics.h>
#include <iostream>

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI gui;   // the editor tests need the message thread
    juce::UnitTestRunner runner;
    runner.setAssertOnFailure (false);

    if (argc > 1)
    {
        juce::Array<juce::UnitTest*> chosen;

        for (auto* t : juce::UnitTest::getAllTests())
            if (t->getName().containsIgnoreCase (argv[1]))
                chosen.add (t);

        runner.runTests (chosen);
    }
    else
    {
        runner.runTestsInCategory ("Stu-Stu-Studio plug-in");
    }

    int failures = 0, passes = 0;

    for (int i = 0; i < runner.getNumResults(); ++i)
    {
        failures += runner.getResult (i)->failures;
        passes   += runner.getResult (i)->passes;
    }

    std::cout << "\n==== " << passes << " checks passed, " << failures << " failed ====\n";
    return failures == 0 ? 0 : 1;
}
