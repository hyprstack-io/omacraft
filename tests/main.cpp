// Runs every test suite in one binary, so bin/test reports them together.
#include <QGuiApplication>

int runOmacraftTests(int argc, char **argv);
int runIsoTests(int argc, char **argv);
int runLightsTests(int argc, char **argv);
int runHyprSettingsTests(int argc, char **argv);
int runOmadamnTests(int argc, char **argv);
int runRektifyTests(int argc, char **argv);
int runRektifyIdsTests(int argc, char **argv);

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    int failures = 0;
    failures += runOmacraftTests(argc, argv);
    failures += runIsoTests(argc, argv);
    failures += runLightsTests(argc, argv);
    failures += runHyprSettingsTests(argc, argv);
    failures += runOmadamnTests(argc, argv);
    failures += runRektifyTests(argc, argv);
    failures += runRektifyIdsTests(argc, argv);
    return failures;
}
