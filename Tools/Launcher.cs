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
            bool test = driveTest || (args.Length == 1 && args[0] == "--test");
            bool drive = driveTest || (args.Length == 1 && args[0] == "--drive");
            string options = drive ? " /Engine/Maps/Entry?Drive" : "";
            options += " -game -windowed -ResX=1280 -ResY=720";
            if (test)
                options += " -RenderOffscreen -unattended -nosplash -NoP4" +
                    " -ExecCmds=\"Automation RunTests Simulation." +
                    (driveTest ? "Drive.R34" : "Garage.WalkAndUse") + "\"" +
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
