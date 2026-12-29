using System;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Text;
using System.IO;
using System.Runtime.InteropServices;
using System.Windows.Forms;

// The engine takes a while to start and shows only a black window meanwhile. This
// covers it until the game reports that it is drawing frames.
internal sealed class LoadingScreen : Form
{
    [DllImport("user32.dll")] private static extern bool SetForegroundWindow(IntPtr window);

    private readonly Process game;
    private readonly string ready, history;
    private readonly Image picture;
    private readonly Stopwatch clock = Stopwatch.StartNew();
    private readonly Timer timer = new Timer();
    private readonly double expected = 30;

    public LoadingScreen(Process game, string folder, string ready)
    {
        this.game = game;
        this.ready = ready;
        history = Path.Combine(folder, @"Saved\LoadSeconds.txt");
        double last;
        // The previous start is the best guess for how long this one takes.
        if (File.Exists(history) && double.TryParse(File.ReadAllText(history), out last) && last > 2) expected = last;
        string image = Path.Combine(folder, @"Tools\Loading.jpg");
        if (File.Exists(image)) picture = Image.FromFile(image);
        Text = "Helsinki Drive and Flight";
        FormBorderStyle = FormBorderStyle.None;
        StartPosition = FormStartPosition.CenterScreen;
        ClientSize = new Size(1280, 720);
        BackColor = Color.FromArgb(9, 11, 15);
        DoubleBuffered = true;
        TopMost = true;
        KeyPreview = true;
        KeyDown += (sender, e) => { if (e.KeyCode == Keys.Escape) WindowState = FormWindowState.Minimized; };
        timer.Interval = 50;
        timer.Tick += (sender, e) => Poll();
        timer.Start();
    }

    private void Poll()
    {
        bool loaded = File.Exists(ready);
        if (!loaded && !game.HasExited && clock.Elapsed.TotalSeconds < 300)
        {
            Invalidate();
            return;
        }
        timer.Stop();
        if (loaded)
        {
            File.WriteAllText(history, clock.Elapsed.TotalSeconds.ToString("0.0"));
            game.Refresh();
            if (game.MainWindowHandle != IntPtr.Zero) SetForegroundWindow(game.MainWindowHandle);
        }
        Close();
    }

    protected override void OnPaint(PaintEventArgs e)
    {
        Graphics g = e.Graphics;
        int width = ClientSize.Width, height = ClientSize.Height;
        float u = width / 1280f;
        if (picture != null)
        {
            float scale = Math.Max(width / (float)picture.Width, height / (float)picture.Height);
            float w = picture.Width * scale, h = picture.Height * scale;
            g.DrawImage(picture, (width - w) / 2, (height - h) / 2, w, h);
        }
        var shade = new Rectangle(0, height / 2, width, height - height / 2);
        using (var brush = new LinearGradientBrush(shade, Color.FromArgb(0, 9, 11, 15), Color.FromArgb(245, 9, 11, 15), 90f))
            g.FillRectangle(brush, shade);
        g.TextRenderingHint = TextRenderingHint.AntiAliasGridFit;
        // Approach full without claiming to be done before the game says so.
        double done = 1 - Math.Exp(-2.2 * clock.Elapsed.TotalSeconds / expected);
        using (var title = new Font("Segoe UI", 34 * u, FontStyle.Bold, GraphicsUnit.Pixel))
        using (var small = new Font("Segoe UI", 16 * u, FontStyle.Regular, GraphicsUnit.Pixel))
        using (var grey = new SolidBrush(Color.FromArgb(190, 196, 204)))
        using (var track = new SolidBrush(Color.FromArgb(50, 255, 255, 255)))
        using (var accent = new SolidBrush(Color.FromArgb(232, 163, 61)))
        {
            g.DrawString("HELSINKI DRIVE AND FLIGHT", title, Brushes.White, 56 * u, height - 140 * u);
            string status = clock.Elapsed.TotalSeconds < expected * .6 ? "Starting the engine" : "Building the world";
            g.DrawString(status + new string('.', 1 + (int)(clock.Elapsed.TotalSeconds * 2) % 3), small, grey, 59 * u, height - 86 * u);
            g.FillRectangle(track, 60 * u, height - 48 * u, width - 120 * u, 5 * u);
            g.FillRectangle(accent, 60 * u, height - 48 * u, (width - 120 * u) * (float)done, 5 * u);
        }
    }
}

internal static class Launcher
{
    // The engine can only take up ray tracing while it starts, and prepares every material for it.
    // So it is asked for only after it was chosen under Options > Graphics.
    // Generated frames need a window of their own kind from the start, which nobody else should have to carry.
    private static string Graphics(string folder)
    {
        string saved = Path.Combine(folder, @"Saved\Config\WindowsEditor\GameUserSettings.ini"), rays = "", frames = " -XeFGOverrideSwapChainDisabled";
        double kind;
        if (File.Exists(saved))
            foreach (string line in File.ReadAllLines(saved))
            {
                if (line.Trim().Equals("FrameGeneration=True", StringComparison.OrdinalIgnoreCase)) frames = "";
                if (line.StartsWith("Light=") && double.TryParse(line.Substring(6), System.Globalization.NumberStyles.Float,
                    System.Globalization.CultureInfo.InvariantCulture, out kind) && kind > 1.5)
                {
                    const string section = "[/Script/Engine.RendererSettings]:";
                    rays = " -ini:Engine:" + section + "r.RayTracing=True," + section + "r.SkinCache.CompileShaders=True," + section + "r.RayTracing.Shadows.Supported=True";
                }
            }
        return rays + frames;
    }

    [DllImport("user32.dll")] private static extern bool SetProcessDPIAware();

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
            bool trackTest = args.Length == 1 && args[0] == "--test-track";
            bool menuTest = args.Length == 1 && args[0] == "--test-menu";
            bool test = menuTest || trackTest || lakeTest || benchmark || trafficTest || worldTest || flightTest || driveTest || (args.Length == 1 && args[0] == "--test");
            bool drive = driveTest || (args.Length == 1 && args[0] == "--drive");
            bool crossing = args.Length == 1 && args[0] == "--traffic";
            string options = crossing ? " /Engine/Maps/Entry?Traffic" : airport ? " /Engine/Maps/Entry?Airport" : fly ? " /Engine/Maps/Entry?Fly" : drive ? " /Engine/Maps/Entry?Drive" : "";
            if (args.Length == 1 && args[0] == "--cold-drive") options = " /Engine/Maps/Entry?Drive?Cold";
            if (args.Length == 1 && args[0] == "--cold-fly") options = " /Engine/Maps/Entry?Fly?Cold";
            if (args.Length == 1 && args[0] == "--cold") options = " /Engine/Maps/Entry?Cold";
            if (lakeTest || args.Length == 1 && args[0] == "--lake") options = " /Engine/Maps/Entry?Lake";
            if (trackTest || args.Length == 1 && args[0] == "--track") options = " /Engine/Maps/Entry?Track";
            bool raceTest = args.Length == 1 && args[0] == "--test-race";
            if (raceTest || args.Length == 1 && args[0] == "--race") options = " /Engine/Maps/Entry?Track?Race";
            test |= raceTest;
            bool mapTest = args.Length == 1 && args[0] == "--test-map";
            if (mapTest) options = " /Engine/Maps/Entry?Track";
            test |= mapTest;
            bool damageTest = args.Length == 1 && args[0] == "--test-damage";
            if (damageTest) options = " /Engine/Maps/Entry?Drive";
            test |= damageTest;
            options += " -game -windowed -ResX=1280 -ResY=720" + Graphics(folder);
            if (test)
                options += " -RenderOffscreen -unattended -nosplash -NoP4" +
                    " -ExecCmds=\"Automation RunTests Simulation." +
                    (damageTest ? "Damage" : mapTest ? "Map.World" : raceTest ? "Race.Ahvenisto" : menuTest ? "Menu.NewGame" : trackTest ? "Track.Ahvenisto" : lakeTest ? "Helsinki.Lake" : benchmark ? "Helsinki.Benchmark" : trafficTest ? "Helsinki.Traffic" : worldTest ? "Helsinki.RoundTrip" : flightTest ? "Flight.B738" : driveTest ? "Drive.R34" : "Garage.WalkAndUse") + "\"" +
                    " -TestExit=\"Automation Test Queue Empty\" -log=LauncherTest.log";
            string ready = Path.Combine(folder, @"Saved\Ready-" + Process.GetCurrentProcess().Id + ".flag");
            if (!test)
            {
                Directory.CreateDirectory(Path.GetDirectoryName(ready));
                File.Delete(ready);
                options += " -nosplash -ReadyFile=\"" + ready + "\"";
            }
            var start = new ProcessStartInfo(editor, "\"" + project + "\"" + options);
            start.WorkingDirectory = folder;
            start.UseShellExecute = false;
            using (var game = Process.Start(start))
            {
                if (!test)
                {
                    SetProcessDPIAware();
                    Application.Run(new LoadingScreen(game, folder, ready));
                    File.Delete(ready);
                    return 0;
                }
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
