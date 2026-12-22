using System;
using System.Diagnostics;
using System.IO;
using System.Windows.Forms;

internal static class Launcher
{
    [STAThread]
    private static int Main(string[] args)
    {
        string folder = AppDomain.CurrentDomain.BaseDirectory;
        try
        {
            string project = Path.Combine(folder, "SimulationGame.uproject");
            string engine = File.ReadAllText(Path.Combine(folder, "Binaries", "EngineRoot.txt")).Trim();
            string editor = Path.Combine(engine, @"Engine\Binaries\Win64\UnrealEditor.exe");
            if (!File.Exists(editor) || !File.Exists(project) ||
                !File.Exists(Path.Combine(folder, @"Binaries\Win64\UnrealEditor-SimulationGame.dll")))
                throw new FileNotFoundException("Missing game files or Unreal Engine.");

            bool driveTest = args.Length == 1 && args[0] == "--test-drive";
            bool flightTest = args.Length == 1 && args[0] == "--test-flight";
            bool fly = flightTest || (args.Length == 1 && args[0] == "--fly");
            bool worldTest = args.Length == 1 && args[0] == "--test-world";
            bool trafficTest = args.Length == 1 && args[0] == "--test-traffic";
            bool airport = trafficTest || worldTest || args.Length == 1 && args[0] == "--airport";
            bool benchmark = args.Length == 1 && args[0] == "--benchmark";
            bool lakeTest = args.Length == 1 && args[0] == "--test-lake";
            bool test = lakeTest || benchmark || trafficTest || worldTest || flightTest || driveTest || (args.Length == 1 && args[0] == "--test");
            bool drive = driveTest || (args.Length == 1 && args[0] == "--drive");
            bool crossing = args.Length == 1 && args[0] == "--traffic";
            string options = crossing ? " /Engine/Maps/Entry?Traffic" : airport ? " /Engine/Maps/Entry?Airport" : fly ? " /Engine/Maps/Entry?Fly" : drive ? " /Engine/Maps/Entry?Drive" : "";
            if (args.Length == 1 && args[0] == "--cold-drive") options = " /Engine/Maps/Entry?Drive?Cold";
            if (args.Length == 1 && args[0] == "--cold-fly") options = " /Engine/Maps/Entry?Fly?Cold";
            if (args.Length == 1 && args[0] == "--cold") options = " /Engine/Maps/Entry?Cold";
            if (lakeTest || args.Length == 1 && args[0] == "--lake") options = " /Engine/Maps/Entry?Lake";
            options += " -game -windowed -ResX=1280 -ResY=720";
            if (test)
                options += " -RenderOffscreen -unattended -nosplash -NoP4" +
                    " -ExecCmds=\"Automation RunTests Simulation." +
                    (lakeTest ? "Helsinki.Lake" : benchmark ? "Helsinki.Benchmark" : trafficTest ? "Helsinki.Traffic" : worldTest ? "Helsinki.RoundTrip" : flightTest ? "Flight.B738" : driveTest ? "Drive.R34" : "Garage.WalkAndUse") + "\"" +
                    " -TestExit=\"Automation Test Queue Empty\" -log=LauncherTest.log";
            var start = new ProcessStartInfo(editor, "\"" + project + "\"" + options);
            start.WorkingDirectory = folder;
            start.UseShellExecute = false;
            using (var game = Process.Start(start))
            {
                if (!test) return 0;
                game.WaitForExit();
                return game.ExitCode;
            }
        }
        catch (Exception error)
        {
            if (args.Length == 0)
                MessageBox.Show(error.Message + "\nRun .\\Build.ps1 in the project folder to rebuild.",
                    "Helsinki Drive and Flight", MessageBoxButtons.OK, MessageBoxIcon.Error);
            return 1;
        }
    }
}
