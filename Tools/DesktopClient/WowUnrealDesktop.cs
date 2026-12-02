using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Device.Location;
using System.Drawing;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Threading;
using System.Windows.Forms;
using System.Web.Script.Serialization;

// Both executables use this file. The game and this editor share the actual UE
// GameUserSettings.ini, including repeated keybinding entries and unknown keys.
internal sealed class Ini
{
    internal readonly List<string> Lines;
    internal Ini(string text) { Lines = text.Replace("\r", "").Split('\n').ToList(); }
    internal static Ini Load(string path) { return new Ini(File.Exists(path) ? File.ReadAllText(path) : ""); }
    static bool Section(string line) { return line.StartsWith("[") && line.EndsWith("]"); }
    internal string Get(string section, string key, string fallback)
    {
        string active = "", result = fallback;
        foreach (string raw in Lines)
        {
            string line = raw.Trim();
            if (Section(line)) active = line.Substring(1, line.Length - 2);
            else if (String.Equals(active, section, StringComparison.OrdinalIgnoreCase))
            {
                int eq = line.IndexOf('=');
                if (eq > 0 && String.Equals(line.Substring(0, eq).Trim(), key, StringComparison.OrdinalIgnoreCase))
                    result = line.Substring(eq + 1).Trim().Trim('"');
            }
        }
        return result;
    }
    internal void Set(string section, string key, string value)
    {
        if (value.IndexOfAny(new[] {'\r', '\n'}) >= 0) throw new ArgumentException("Setting must be a single line.");
        string active = ""; int insert = -1;
        for (int i = 0; i < Lines.Count; ++i)
        {
            string line = Lines[i].Trim();
            if (Section(line))
            {
                if (String.Equals(active, section, StringComparison.OrdinalIgnoreCase) && insert < 0) insert = i;
                active = line.Substring(1, line.Length - 2);
            }
            else if (String.Equals(active, section, StringComparison.OrdinalIgnoreCase))
            {
                int eq = line.IndexOf('=');
                if (eq > 0 && String.Equals(line.Substring(0, eq).Trim(), key, StringComparison.OrdinalIgnoreCase))
                { Lines[i] = key + "=" + value; return; }
            }
        }
        if (insert < 0 && String.Equals(active, section, StringComparison.OrdinalIgnoreCase)) insert = Lines.Count;
        if (insert < 0) { Lines.Add(""); Lines.Add("[" + section + "]"); insert = Lines.Count; }
        Lines.Insert(insert, key + "=" + value);
    }
    internal void Save(string path)
    {
        Directory.CreateDirectory(Path.GetDirectoryName(path));
        string temp = path + "." + Guid.NewGuid().ToString("N") + ".tmp";
        try
        {
            File.WriteAllText(temp, String.Join("\r\n", Lines), new UTF8Encoding(false));
            if (File.Exists(path)) File.Replace(temp, path, path + ".bak");
            else File.Move(temp, path);
        }
        finally { if (File.Exists(temp)) File.Delete(temp); }
    }
}

internal static class UiLoc
{
    // 0 = English, 1 = Simplified Chinese (zh-CN), 2 = Traditional Chinese (zh-TW)
    internal static readonly int Lang = DetectLang();
    static int DetectLang()
    {
        try
        {
            string saved = Ini.Load(Client.SettingsPath).Get(Client.Prefs, "Locale", "Auto");
            if (String.Equals(saved, "zhTW", StringComparison.OrdinalIgnoreCase)) return 2;
            if (String.Equals(saved, "zhCN", StringComparison.OrdinalIgnoreCase)) return 1;
        }
        catch (Exception) { }
        string ui = CultureInfo.CurrentUICulture.Name;
        if (ui.StartsWith("zh-TW", StringComparison.OrdinalIgnoreCase) ||
            ui.StartsWith("zh-HK", StringComparison.OrdinalIgnoreCase) ||
            ui.StartsWith("zh-MO", StringComparison.OrdinalIgnoreCase) ||
            ui.StartsWith("zh-Hant", StringComparison.OrdinalIgnoreCase)) return 2;
        if (ui.StartsWith("zh", StringComparison.OrdinalIgnoreCase)) return 1;
        return 0;
    }
    internal static string T(string en, string zhCn, string zhTw) { return Lang == 2 ? zhTw : (Lang == 1 ? zhCn : en); }
    internal static Font UiFont()
    {
        if (Lang == 2) return new Font("Microsoft JhengHei UI", 9.5f);
        if (Lang == 1) return new Font("Microsoft YaHei UI", 9.5f);
        return new Font("Segoe UI", 10f);
    }
}

internal static class Client
{
    internal const string Video = "/Script/Engine.GameUserSettings";
    internal const string Prefs = "WowUnreal.ClientPreferences";
    internal static readonly string Root = AppDomain.CurrentDomain.BaseDirectory;
    // Everything that belongs to the player lives in User\ and survives every build.
    internal static readonly string UserRoot = PrepareUserRoot();
    internal static readonly string SettingsPath = Path.Combine(UserRoot, "Settings", "GameUserSettings.ini");
    static string PrepareUserRoot()
    {
        string user = Path.Combine(Root, "User");
        try
        {
            Directory.CreateDirectory(user);
            // One-time move from the old flat layout (Settings, Interface ... beside Launcher.exe).
            foreach (string name in new[] { "Settings", "Interface", "Data", "Sky", "Sound", "UserSounds", "Screenshot", "Logs" })
            {
                string from = Path.Combine(Root, name), to = Path.Combine(user, name);
                try { if (Directory.Exists(from) && !Directory.Exists(to)) Directory.Move(from, to); }
                catch (Exception) { /* a locked folder stays where it is; the game falls back to it */ }
            }
        }
        catch (Exception) { }
        return user;
    }
    internal static string SessionName
    {
        get { using (var sha = SHA256.Create()) return "Local\\WowUnreal-" + BitConverter.ToString(sha.ComputeHash(Encoding.UTF8.GetBytes(Root.ToUpperInvariant()))).Replace("-", ""); }
    }
    [DllImport("user32.dll")] static extern bool SetProcessDPIAware();
    [DllImport("user32.dll")] static extern bool SetProcessDpiAwarenessContext(IntPtr value);

    [STAThread]
    static int Main(string[] args)
    {
        try
        {
            if (args.Length >= 2 && args[0] == "--self-test") { SelfTest(args[1]); return 0; }
            if (args.Length >= 2 && args[0] == "--validate") { Validate(args[1]); return 0; }
            if (args.Length >= 4 && args[0] == "--initialize") { Initialize(args[1], args[2], args[3]); return 0; }
            try { SetProcessDpiAwarenessContext(new IntPtr(-4)); } catch (EntryPointNotFoundException) { SetProcessDPIAware(); }
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            if (args.Length >= 2 && args[0] == "--render-splash-preview") { StartupPresentation.Preview(args[1]); return 0; }
            if (args.Length >= 2 && args[0] == "--render-preview")
            {
                using (var form = new SettingsWindow(true))
                using (var bitmap = new Bitmap(form.Width, form.Height))
                {
                    form.ShowInTaskbar = false; form.Opacity = 0;
                    form.StartPosition = FormStartPosition.Manual; form.Location = new Point(-30000, -30000);
                    form.Show(); if (args.Length >= 3) form.SelectPreviewTab(args[2]); Application.DoEvents(); form.PerformLayout();
                    form.DrawToBitmap(bitmap, new Rectangle(0, 0, form.Width, form.Height));
                    bitmap.Save(args[1], System.Drawing.Imaging.ImageFormat.Png);
                    form.Close();
                }
                return 0;
            }
#if SETTINGS_APP
            Application.Run(new SettingsWindow());
#else
            if (args.Any(a => a.Equals("-settings", StringComparison.OrdinalIgnoreCase))) Application.Run(new SettingsWindow());
            else Launch(args);
#endif
            return 0;
        }
        catch (Exception ex)
        {
            if (args.Length >= 2 && (args[0] == "--self-test" || args[0] == "--validate")) { File.WriteAllText(args[1], "FAIL\r\n" + ex); return 1; }
            if (args.Length >= 2 && args[0] == "--render-preview") { File.WriteAllText(args[1] + ".error.txt", ex.ToString()); return 1; }
            if (args.Length >= 1 && args[0] == "--initialize") { File.WriteAllText(Path.Combine(Root, "initialize-error.log"), ex.ToString()); return 1; }
            if (args.Any(a => a.Equals("-RenderOffscreen", StringComparison.OrdinalIgnoreCase))) { File.WriteAllText(Path.Combine(Root, "startup-error.log"), ex.ToString()); return 1; }
            MessageBox.Show(ex.Message + (ex is GameExitException ? "" : UiLoc.T(
                "\n\nUse WowUnrealSettings.exe to check the data folder and settings.",
                "\n\n请使用 WowUnrealSettings.exe 检查数据文件夹与相关设置。",
                "\n\n請使用 WowUnrealSettings.exe 檢查資料夾與相關設定。")), "WowUnreal", MessageBoxButtons.OK, MessageBoxIcon.Error);
            return 1;
        }
    }
    internal static string Quote(string value)
    {
        // Windows CommandLineToArgvW quoting, including trailing backslashes.
        var b = new StringBuilder("\""); int slashes = 0;
        foreach (char c in value)
        {
            if (c == '\\') { ++slashes; continue; }
            b.Append('\\', slashes * (c == '"' ? 2 : 1)); slashes = 0;
            if (c == '"') b.Append('\\'); b.Append(c);
        }
        b.Append('\\', slashes * 2); return b.Append('"').ToString();
    }
    internal static string DataFolder(string raw)
    {
        string value = Environment.ExpandEnvironmentVariables(raw.Trim().Trim('"'));
        if (String.IsNullOrWhiteSpace(value)) throw new InvalidOperationException(UiLoc.T(
            "Select your World of Warcraft 3.3.5a Data folder in Settings first.",
            "请先在设置中选择您的魔兽世界 3.3.5a Data 文件夹。",
            "請先在設定中選擇您的魔獸世界 3.3.5a Data 資料夾。"));
        value = Path.GetFullPath(value);
        if (File.Exists(Path.Combine(value, "Data", "common.MPQ"))) value = Path.Combine(value, "Data");
        if (!File.Exists(Path.Combine(value, "common.MPQ"))) throw new InvalidOperationException(UiLoc.T(
            "common.MPQ was not found in the selected Data folder.",
            "在所选 Data 文件夹中未找到 common.MPQ。",
            "在所選 Data 資料夾中未找到 common.MPQ。"));
        return value.TrimEnd(Path.DirectorySeparatorChar);
    }
    /// <summary>Per-server data: any client Data folder with MPQ archives (Vanilla has no common.MPQ).</summary>
    internal static string ServerDataFolder(string raw)
    {
        string value = Path.GetFullPath(Environment.ExpandEnvironmentVariables(raw.Trim().Trim('"')));
        if (Directory.Exists(Path.Combine(value, "Data")) && Directory.GetFiles(Path.Combine(value, "Data"), "*.mpq").Length > 0) value = Path.Combine(value, "Data");
        if (!Directory.Exists(value) || Directory.GetFiles(value, "*.mpq").Length == 0) throw new InvalidOperationException(UiLoc.T(
            "No MPQ archives found in " + value + ". Choose the server's WoW Data folder.",
            "在 " + value + " 中未找到任何 MPQ 文件。请选择该服务器对应的魔兽世界 Data 文件夹。",
            "在 " + value + " 中未找到任何 MPQ 檔案。請選擇該伺服器對應的魔獸世界 Data 資料夾。"));
        return value.TrimEnd(Path.DirectorySeparatorChar);
    }
    internal static void SetDisplay(Ini ini, int width, int height, int mode)
    {
        if (width < 800 || height < 600 || width > 16384 || height > 16384 || mode < 0 || mode > 2)
            throw new InvalidOperationException(UiLoc.T(
                "Choose a valid resolution and display mode.",
                "请选择有效的分辨率与显示模式。",
                "請選擇有效的解析度與顯示模式。"));
        ini.Set(Video, "Version", "5");
        foreach (string key in new[] {"ResolutionSizeX", "LastUserConfirmedResolutionSizeX", "DesiredScreenWidth", "LastUserConfirmedDesiredScreenWidth"}) ini.Set(Video, key, width.ToString());
        foreach (string key in new[] {"ResolutionSizeY", "LastUserConfirmedResolutionSizeY", "DesiredScreenHeight", "LastUserConfirmedDesiredScreenHeight"}) ini.Set(Video, key, height.ToString());
        ini.Set(Video, "FullscreenMode", mode.ToString());
        ini.Set(Video, "LastConfirmedFullscreenMode", mode.ToString());
        ini.Set(Video, "PreferredFullscreenMode", mode == 0 ? "0" : "1");
    }
    static void Initialize(string project, string engine, string dataFolder)
    {
        string profiles = Path.Combine(Path.GetDirectoryName(SettingsPath), "WowCredentials.json");
        if (!File.Exists(profiles))
        {
            string projectRoot = Path.GetDirectoryName(project);
            // A package update preserves the destination. Prefer already-shared
            // profiles, then the pre-standalone stores; retain every source.
            string[] previousStores = {
                Path.Combine(projectRoot, "dist", "User", "Settings", "WowCredentials.json"),
                Path.Combine(projectRoot, "dist", "Settings", "WowCredentials.json"),
                Path.Combine(Root, "WowUnreal", "Saved", "WowCredentials.json"),
                Path.Combine(projectRoot, "Saved", "WowCredentials.json")
            };
            foreach (string previous in previousStores)
            {
                if (!File.Exists(previous)) continue;
                Directory.CreateDirectory(Path.GetDirectoryName(profiles));
                File.Copy(previous, profiles, false);
                break;
            }
        }
        string pathsFile = Path.Combine(Root, "ClientPaths.ini");
        if (!File.Exists(pathsFile))
        {
            var paths = new Ini("; Development launcher paths. No WoW assets are distributed here.\n");
            paths.Set("Development", "Project", project);
            paths.Set("Development", "EngineExecutable", engine);
            paths.Save(pathsFile);
        }
        if (!File.Exists(SettingsPath))
        {
            string legacy = Path.Combine(Path.GetDirectoryName(project), "Saved", "Config", "WindowsEditor", "GameUserSettings.ini");
            var settings = Ini.Load(legacy);
            // First setup uses the user's requested 1080p window. Preserve all
            // existing bindings/preferences; subsequent builds never reset it.
            SetDisplay(settings, 1920, 1080, 2);
            if (!String.IsNullOrWhiteSpace(dataFolder)) settings.Set(Prefs, "DataSource", DataFolder(dataFolder));
            settings.Save(SettingsPath);
        }
    }
    internal static string ProfilesPath { get { return Path.Combine(Path.GetDirectoryName(SettingsPath), "WowCredentials.json"); } }
    /// <summary>Saved server profiles written by the client (all fields kept, including sealed passwords).</summary>
    internal static List<Dictionary<string, object>> LoadProfiles()
    {
        var result = new List<Dictionary<string, object>>();
        if (!File.Exists(ProfilesPath)) return result;
        var items = new JavaScriptSerializer().DeserializeObject(File.ReadAllText(ProfilesPath, Encoding.UTF8)) as object[];
        if (items != null) foreach (object item in items) { var profile = item as Dictionary<string, object>; if (profile != null) result.Add(profile); }
        return result;
    }
    internal static void SaveProfiles(List<Dictionary<string, object>> profiles)
    {
        string temp = ProfilesPath + ".tmp";
        File.WriteAllText(temp, new JavaScriptSerializer().Serialize(profiles.ToArray()), new UTF8Encoding(false));
        if (File.Exists(ProfilesPath)) File.Replace(temp, ProfilesPath, ProfilesPath + ".bak"); else File.Move(temp, ProfilesPath);
    }
    internal static string ProfileText(Dictionary<string, object> profile, string key)
    {
        object value; return profile.TryGetValue(key, out value) && value != null ? Convert.ToString(value, CultureInfo.InvariantCulture) : "";
    }
    /// <summary>Profiles of one server share a data folder: address, port and game version.</summary>
    internal static string ServerKey(Dictionary<string, object> profile)
    {
        string version = ProfileText(profile, "game_version"); if (version == "") version = "2";
        return ProfileText(profile, "server").Trim().ToLowerInvariant() + ":" + ProfileText(profile, "port") + "|" + version;
    }
    internal static string PackagedClient { get { return Path.Combine(Root, "WowUnreal", "Binaries", "Win64", "WowUnreal.exe"); } }
    static string[] Arguments(string[] user, string project)
    {
        var result = new List<string>();
        if (!String.IsNullOrEmpty(project)) result.AddRange(new[] {project, "/Game/Maps/WowWorld", "-game", "-LiveCoding=false"});
        result.AddRange(new[] {"-nosplash", "-dx12", "-testscene=login", "-GameUserSettingsINI=" + SettingsPath});
        result.AddRange(user);
        return result.ToArray();
    }
    static void Launch(string[] args)
    {
        using (var gate = new Mutex(false, SessionName))
        {
            bool acquired; try { acquired = gate.WaitOne(0); } catch (AbandonedMutexException) { acquired = true; }
            if (!acquired) throw new InvalidOperationException("This client or its Settings window is already running.");
            try
            {
                var paths = Ini.Load(Path.Combine(Root, "ClientPaths.ini"));
                string engine = paths.Get("Development", "EngineExecutable", "");
                string project = paths.Get("Development", "Project", "");
                if (File.Exists(PackagedClient)) { engine = PackagedClient; project = null; }
                else if (!File.Exists(engine) || !File.Exists(project)) throw new InvalidOperationException("The client files are missing. Keep the Engine and WowUnreal folders beside Launcher.exe.");
                DataFolder(Ini.Load(SettingsPath).Get(Prefs, "DataSource", ""));
                var start = new ProcessStartInfo(engine, String.Join(" ", Arguments(args, project).Select(Quote)))
                { UseShellExecute = false, WorkingDirectory = project == null ? Path.GetDirectoryName(engine) : Path.GetDirectoryName(project) };
                StartupPresentation.Run(start, args);
            }
            finally { gate.ReleaseMutex(); }
        }
    }
    static void Validate(string report)
    {
        var paths = Ini.Load(Path.Combine(Root, "ClientPaths.ini"));
        bool packaged = File.Exists(PackagedClient);
        if (!packaged && (!File.Exists(paths.Get("Development", "EngineExecutable", "")) || !File.Exists(paths.Get("Development", "Project", "")))) throw new Exception("Client files missing");
        var ini = Ini.Load(SettingsPath);
        DataFolder(ini.Get(Prefs, "DataSource", ""));
        File.WriteAllText(report, (packaged ? "PASS: packaged standalone client and external Data found; no Editor/project required.\r\n" : "PASS: development engine/project/data found.\r\n") + SettingsPath);
    }
    static void SelfTest(string report)
    {
        string dir = Path.Combine(Path.GetDirectoryName(Path.GetFullPath(report)), "settings-test-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(dir);
        string file = Path.Combine(dir, "GameUserSettings.ini");
        var ini = new Ini("; keep comment\n[Bindings]\nProfileV2=ONE|W|\nProfileV2=TWO|S|\n[Unknown]\nKey=untouched\n");
        SetDisplay(ini, 1920, 1080, 2);
        ini.Set(Prefs, "DataSource", "C:\\Spill med mellomrom\\ÆØÅ\\Data");
        ini.Save(file);
        var second = Ini.Load(file);
        if (second.Get(Video, "FullscreenMode", "") != "2" || second.Get(Video, "ResolutionSizeX", "") != "1920") throw new Exception("Display persistence failed");
        if (second.Lines.Count(x => x.StartsWith("ProfileV2=")) != 2 || second.Get("Unknown", "Key", "") != "untouched") throw new Exception("Unrelated data lost");
        if (!second.Get(Prefs, "DataSource", "").Contains("ÆØÅ")) throw new Exception("Unicode path lost");
        SetDisplay(second, 3840, 2160, 1); second.Save(file);
        if (!File.Exists(file + ".bak") || Ini.Load(file + ".bak").Get(Video, "ResolutionSizeX", "") != "1920") throw new Exception("Atomic backup failed");
        var launch = Arguments(new[] { "-offline" }, "E:\\Project with spaces\\WowUnreal.uproject");
        if (!launch.Contains("-offline") || !launch.Any(x => x.StartsWith("-GameUserSettingsINI=")) || launch.Any(x => x.StartsWith("-resx"))) throw new Exception("Arguments override settings");
        var standalone = Arguments(new[] { "-offline" }, null);
        if (standalone.Contains("-game") || standalone.Any(x => x.EndsWith(".uproject")) || !standalone.Contains("-offline")) throw new Exception("Standalone must not depend on an Editor project");
        if (Quote("a b\\") != "\"a b\\\\\"") throw new Exception("Trailing slash quoting failed");
        bool rejected = false; try { SetDisplay(second, -1, 1080, 2); } catch (InvalidOperationException) { rejected = true; }
        if (!rejected) throw new Exception("Invalid display accepted");
        File.WriteAllText(report, "PASS: settings reopen, Unicode/spaces, repeated bindings, unknown keys, atomic backup, offline/shared-INI arguments, quoting, invalid resolution rejection.\r\nFixtures: " + dir);
    }
}

internal sealed class SettingsWindow : Form
{
    readonly TextBox data = new TextBox();
    readonly ComboBox resolution = new ComboBox();
    readonly ComboBox mode = new ComboBox();
    readonly TextBox raw = new TextBox();
    readonly List<Action<Ini>> writers = new List<Action<Ini>>();
    Action saveProfiles;
    Func<bool> profilesPending; // a server's Data folder differs from WowCredentials.json
    DataGridView serverGrid;
    readonly Label status = new Label();
    Mutex gate;
    bool ownsGate, rawEdited, loading = true;
    GeoCoordinateWatcher locationWatcher;
    System.Windows.Forms.Timer locationTimeout;
    Button locateButton;
    readonly bool preview;
    protected override bool ShowWithoutActivation { get { return preview || base.ShowWithoutActivation; } }

    internal SettingsWindow(bool preview = false)
    {
        this.preview = preview;
        Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath);
        Text = UiLoc.T("WowUnreal Settings", "WowUnreal 设置", "WowUnreal 設定"); ClientSize = new Size(760, 720); MinimumSize = new Size(680, 560);
        StartPosition = FormStartPosition.CenterScreen; AutoScaleMode = AutoScaleMode.Dpi;
        Font = UiLoc.UiFont();
        var ini = Ini.Load(Client.SettingsPath);
        var layout = new TableLayoutPanel { Dock = DockStyle.Fill, RowCount = 4, ColumnCount = 1, Padding = new Padding(16) };
        layout.RowStyles.Add(new RowStyle(SizeType.Absolute, 52)); layout.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
        layout.RowStyles.Add(new RowStyle(SizeType.Absolute, 50)); layout.RowStyles.Add(new RowStyle(SizeType.Absolute, 45));
        Controls.Add(layout);
        layout.Controls.Add(new Label { Text = UiLoc.T(
            "Settings are shared with the client. Close the client before editing.\nSelect your local WoW Data folder before starting the client.",
            "设置与游戏客户端共用，修改前请先关闭客户端。\n启动游戏前请先选择本地的魔兽世界 Data 文件夹。",
            "設定與遊戲客戶端共用，修改前請先關閉客戶端。\n啟動遊戲前請先選擇本機的魔獸世界 Data 資料夾。"), Dock = DockStyle.Fill }, 0, 0);
        var tabs = new TabControl { Dock = DockStyle.Fill }; layout.Controls.Add(tabs, 0, 1);
        var general = Page(tabs, UiLoc.T("Data / Display", "数据 / 显示", "資料 / 顯示"));
        data.Text = ini.Get(Client.Prefs, "DataSource", "");
        Row(general, UiLoc.T("WoW 3.3.5a Data folder", "魔兽世界 3.3.5a Data 文件夹", "魔獸世界 3.3.5a Data 資料夾"), data);
        var browse = new Button { Text = UiLoc.T("Browse…", "浏览…", "瀏覽…"), AutoSize = true };
        browse.Click += delegate { using (var picker = new FolderBrowserDialog { Description = UiLoc.T("Choose your local WoW 3.3.5a Data folder", "选择本地魔兽世界 3.3.5a Data 文件夹", "選擇本機魔獸世界 3.3.5a Data 資料夾"), SelectedPath = data.Text }) if (picker.ShowDialog(this) == DialogResult.OK) data.Text = picker.SelectedPath; };
        Row(general, "", browse);
        var locale = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList };
        string savedLocale = ini.Get(Client.Prefs, "Locale", "Auto");
        Action refreshLocales = delegate {
            string previous = locale.SelectedItem as string ?? savedLocale;
            locale.Items.Clear(); locale.Items.Add(UiLoc.T("Auto (WoW Config.wtf / available language)", "自动（跟随 Config.wtf / 可用语言）", "自動（跟隨 Config.wtf / 可用語言）"));
            string root = data.Text.Trim();
            if (Directory.Exists(Path.Combine(root, "Data"))) root = Path.Combine(root, "Data");
            foreach (string code in new[] { "enUS", "enGB", "deDE", "frFR", "esES", "esMX", "ruRU", "koKR", "zhCN", "zhTW" })
                if (Directory.Exists(Path.Combine(root, code))) locale.Items.Add(code);
            locale.SelectedIndex = locale.Items.Contains(previous) ? locale.Items.IndexOf(previous) : 0;
        };
        refreshLocales();
        data.TextChanged += delegate { refreshLocales(); };
        Row(general, UiLoc.T("Language / Locale", "语言 / 地区", "語言 / 地區"), locale);
        Row(general, "", new Label { Text = UiLoc.T(
            "Uses installed language folders. Applies after restarting the client.\nCustom / HD packs remain enabled.",
            "使用已安装的客户端语言文件夹，重启客户端后生效。\n自定义与高清资源包将保持启用。",
            "使用已安裝的客戶端語言資料夾，重啟客戶端後生效。\n自訂與高畫質資源包將維持啟用。"), AutoSize = true });
        writers.Add(delegate(Ini settings) { settings.Set(Client.Prefs, "Locale", locale.SelectedIndex > 0 ? (string)locale.SelectedItem : "Auto"); });
        mode.DropDownStyle = ComboBoxStyle.DropDownList; mode.Items.AddRange(new object[] {
            UiLoc.T("Fullscreen", "全屏", "全螢幕"),
            UiLoc.T("Borderless (desktop size)", "无边框窗口（桌面分辨率）", "無邊框視窗（桌面解析度）"),
            UiLoc.T("Windowed", "窗口模式", "視窗模式") });
        int m; mode.SelectedIndex = Int32.TryParse(ini.Get(Client.Video, "FullscreenMode", "2"), out m) && m >= 0 && m <= 2 ? m : 2;
        Row(general, UiLoc.T("Display mode", "显示模式", "顯示模式"), mode);
        resolution.Items.AddRange(new object[] { "1280 x 720", "1600 x 900", "1920 x 1080", "2560 x 1440", "3840 x 2160" });
        resolution.Text = ini.Get(Client.Video, "ResolutionSizeX", "1920") + " x " + ini.Get(Client.Video, "ResolutionSizeY", "1080");
        resolution.TextChanged += delegate { if (!loading && mode.SelectedIndex == 1) mode.SelectedIndex = 2; };
        Row(general, UiLoc.T("Window resolution", "窗口分辨率", "視窗解析度"), resolution);
        Row(general, "", new Label { Text = UiLoc.T(
            "Selecting a resolution switches borderless to windowed.\nUse render scale for lower rendering resolution in borderless.",
            "选择分辨率会自动将无边框模式切换为窗口模式。\n无边框模式下请使用渲染比例调整内部渲染分辨率。",
            "選擇解析度會自動將無邊框模式切換為視窗模式。\n無邊框模式下請使用渲染比例調整內部渲染解析度。"), AutoSize = true });
        Bool(general, ini, Client.Video, "bUseVSync", UiLoc.T("VSync", "垂直同步", "垂直同步"), true);
        Number(general, ini, Client.Video, "FrameRateLimit", UiLoc.T("FPS limit (0 = unlimited)", "帧率上限（0 = 不限）", "幀率上限（0 = 不限）"), 60, 0, 1000);
        Number(general, ini, Client.Prefs, "PreferredRefreshRate", UiLoc.T("Preferred refresh / FPS", "首选刷新率 / 帧率", "首選更新率 / 幀率"), 60, 0, 1000);
        var servers = Page(tabs, UiLoc.T("Servers", "服务器", "伺服器"));
        BuildServersPage(servers);
        var video = Page(tabs, UiLoc.T("Graphics", "画质", "畫質"));
        Number(video, ini, "ScalabilityGroups", "sg.ResolutionQuality", UiLoc.T("Render scale (%)", "渲染比例 (%)", "渲染比例 (%)"), 100, 50, 150);
        foreach (var q in new[] {
            Tuple.Create("ViewDistance", UiLoc.T("ViewDistance quality (0–4)", "视距质量 (0–4)", "視距品質 (0–4)")),
            Tuple.Create("AntiAliasing", UiLoc.T("AntiAliasing quality (0–4)", "抗锯齿质量 (0–4)", "抗鋸齒品質 (0–4)")),
            Tuple.Create("Shadow", UiLoc.T("Shadow quality (0–4)", "阴影质量 (0–4)", "陰影品質 (0–4)")),
            Tuple.Create("GlobalIllumination", UiLoc.T("GlobalIllumination quality (0–4)", "全局光照质量 (0–4)", "全域光照品質 (0–4)")),
            Tuple.Create("Reflection", UiLoc.T("Reflection quality (0–4)", "反射质量 (0–4)", "反射品質 (0–4)")),
            Tuple.Create("PostProcess", UiLoc.T("PostProcess quality (0–4)", "后期处理质量 (0–4)", "後製處理品質 (0–4)")),
            Tuple.Create("Texture", UiLoc.T("Texture quality (0–4)", "贴图质量 (0–4)", "貼圖品質 (0–4)")),
            Tuple.Create("Effects", UiLoc.T("Effects quality (0–4)", "特效质量 (0–4)", "特效品質 (0–4)")),
            Tuple.Create("Foliage", UiLoc.T("Foliage quality (0–4)", "植被质量 (0–4)", "植被品質 (0–4)")),
            Tuple.Create("Shading", UiLoc.T("Shading quality (0–4)", "着色质量 (0–4)", "著色品質 (0–4)")),
            Tuple.Create("Landscape", UiLoc.T("Landscape quality (0–4)", "地形质量 (0–4)", "地形品質 (0–4)")) })
            Number(video, ini, "ScalabilityGroups", "sg." + q.Item1 + "Quality", q.Item2, 2, 0, 4);
        Choice(video, ini, "AntiAliasingMethod", UiLoc.T("Anti-aliasing", "抗锯齿 / 超分辨率", "抗鋸齒 / 超解析度"), new[] { UiLoc.T("Off", "关闭", "關閉"), "FXAA", "TAA", "TSR", "AMD FSR" }, 3);
        Choice(video, ini, "FsrQualityMode", UiLoc.T("FSR quality", "FSR 质量模式", "FSR 品質模式"), new[] {
            UiLoc.T("Native AA", "原生抗锯齿", "原生抗鋸齒"),
            UiLoc.T("Quality", "质量", "品質"),
            UiLoc.T("Balanced", "平衡", "平衡"),
            UiLoc.T("Performance", "性能", "效能"),
            UiLoc.T("Ultra performance", "超级性能", "極致效能") }, 1);
        foreach (var opt in new[] {
            Tuple.Create("DepthOfField", UiLoc.T("Depth of Field", "景深效果", "景深效果")),
            Tuple.Create("MotionBlur", UiLoc.T("Motion Blur", "动态模糊", "動態模糊")),
            Tuple.Create("FrameGeneration", UiLoc.T("Frame Generation", "帧生成", "影格生成")),
            Tuple.Create("DarkerRealisticLighting", UiLoc.T("Darker Realistic Lighting", "更暗更真实的光照", "更暗更真實的光照")),
            Tuple.Create("PerformanceTimings", UiLoc.T("Show CPU/GPU Frame Timings", "显示 CPU/GPU 帧耗时", "顯示 CPU/GPU 幀耗時")),
            Tuple.Create("PerformanceRenderingStatus", UiLoc.T("Show Rendering Feature Status", "显示渲染特性状态", "顯示渲染特性狀態")) })
            Bool(video, ini, Client.Prefs, opt.Item1, opt.Item2, false);
        Number(video, ini, Client.Prefs, "DepthOfFieldStrength", UiLoc.T("Depth of Field strength (0.5–4)", "景深强度 (0.5–4)", "景深強度 (0.5–4)"), 2, 0.5m, 4, 1);
        Bool(video, ini, Client.Prefs, "VolumetricFog", UiLoc.T("Volumetric fog", "体积雾", "體積霧"), false);
        Bool(video, ini, Client.Prefs, "Lumen", UiLoc.T("Lumen global illumination", "Lumen 全局光照", "Lumen 全域光照"), false);
        Bool(video, ini, Client.Prefs, "HardwareRayTracing", UiLoc.T("Hardware ray tracing", "硬件光线追踪", "硬體光線追蹤"), false);
        Number(video, ini, Client.Prefs, "Gamma", UiLoc.T("Gamma (1.6–3.0)", "伽马值 (1.6–3.0)", "伽瑪值 (1.6–3.0)"), 2.2m, 1.6m, 3m, 2);
        var weather = Page(tabs, UiLoc.T("Weather", "天气", "天氣"));
        var weatherSource = Choice(weather, ini, "WeatherSource", UiLoc.T("Weather source", "天气来源", "天氣來源"), new[] {
            UiLoc.T("Server (zone simulation offline)", "服务器（离线时区域模拟）", "伺服器（離線時區域模擬）"),
            UiLoc.T("Real weather adapted to zone", "现实天气适配区域", "現實天氣適配區域"),
            UiLoc.T("Zone simulation", "区域模拟", "區域模擬") }, 0);
        var locationEnabled = Bool(weather, ini, Client.Prefs, "WeatherLocationConfigured", UiLoc.T("Use this location for real weather", "使用此位置获取现实天气", "使用此位置取得現實天氣"), false);
        var latitude = Number(weather, ini, Client.Prefs, "WeatherLatitude", UiLoc.T("Latitude", "纬度", "緯度"), 0, -90, 90, 5);
        var longitude = Number(weather, ini, Client.Prefs, "WeatherLongitude", UiLoc.T("Longitude", "经度", "經度"), 0, -180, 180, 5);
        locateButton = new Button { Text = UiLoc.T("Use my location (Windows)", "使用我的位置（Windows）", "使用我的位置（Windows）"), AutoSize = true };
        locateButton.Click += delegate { FindLocation(latitude, longitude, locationEnabled, weatherSource); };
        Row(weather, UiLoc.T("Detect location", "自动定位", "自動定位"), locateButton);
        var privacy = new Button { Text = UiLoc.T("Windows location permissions", "Windows 位置权限设置", "Windows 位置權限設定"), AutoSize = true };
        privacy.Click += delegate { try { Process.Start(new ProcessStartInfo("ms-settings:privacy-location") { UseShellExecute = true }); } catch (Exception ex) { status.Text = ex.Message; } };
        Row(weather, UiLoc.T("Location access", "位置权限", "位置權限"), privacy);
        Row(weather, UiLoc.T("Real weather", "现实天气说明", "現實天氣說明"), new Label { Text = UiLoc.T(
            "Use Windows location or enter coordinates manually.\nWindows controls access; location is requested only on click.\nPress Save to store the location on this computer.\nThe game sends the saved coordinates to Open-Meteo.com.\nWeather data: Open-Meteo.com (CC BY 4.0), every 15 minutes.\nRestart the game to apply. Update location here when travelling.\nSnow in cold zones; dust in dry zones.",
            "可使用 Windows 定位或手动输入经纬度。\n点击保存后将坐标存于本机，每 15 分钟向 Open-Meteo.com 获取天气数据。\n修改后请重启游戏生效。寒冷地区下雪，干燥地区扬沙。",
            "可使用 Windows 定位或手動輸入經緯度。\n點擊儲存後將座標存於本機，每 15 分鐘向 Open-Meteo.com 取得天氣資料。\n修改後請重啟遊戲生效。寒冷地區下雪，乾燥地區揚沙。"), AutoSize = true });
        Slider(weather, ini, "DistanceFog", UiLoc.T("Distance fog (100% = as in WoW, 0 = off)", "远景雾（100% = 原版，0 = 关闭）", "遠景霧（100% = 原版，0 = 關閉）"), 1m, 0m, 2m);
        Bool(weather, ini, Client.Prefs, "weatherlens", UiLoc.T("Rain and melting snow on camera", "镜头雨滴与融雪效果", "鏡頭雨滴與融雪效果"), true);
        Bool(weather, ini, Client.Prefs, "wetlens", UiLoc.T("Wet camera lens", "离水后镜头水滴", "離水後鏡頭水滴"), true);
        Bool(weather, ini, Client.Prefs, "frostlens", UiLoc.T("Frost on camera lens", "寒冷天气镜头结霜", "寒冷天氣鏡頭結霜"), false);
        Row(weather, UiLoc.T("Moon", "月亮贴图", "月亮貼圖"), new Label { Text = UiLoc.T(
            "The moon phase follows today's real date.\nFor a photographic moon, save an equirectangular moon colour map\n(e.g. NASA SVS \"CGI Moon Kit\", public domain) as User\\Sky\\Moon.jpg\n(beside Launcher.exe). Restart the game to apply.\nMoon and sun size: in game, Options > Experimental.",
            "月相随现实日期变化。如需高清摄影月亮，可将贴图保存为 User\\Sky\\Moon.jpg 后重启。\n日月大小可在游戏内「选项 > 实验功能」中调节。",
            "月相隨現實日期變化。如需高畫質攝影月亮，可將貼圖儲存為 User\\Sky\\Moon.jpg 後重啟。\n日月大小可在遊戲內「選項 > 實驗功能」中調整。"), AutoSize = true });
        var audio = Page(tabs, UiLoc.T("Sound", "声音", "聲音"));
        foreach (var vol in new[] {
            Tuple.Create("MasterVolume", UiLoc.T("MasterVolume (0–1)", "主音量 (0–1)", "主音量 (0–1)"), 1m),
            Tuple.Create("MusicVolume", UiLoc.T("MusicVolume (0–1)", "音乐音量 (0–1)", "音樂音量 (0–1)"), 0.5m),
            Tuple.Create("SfxVolume", UiLoc.T("SfxVolume (0–1)", "音效音量 (0–1)", "音效音量 (0–1)"), 0.5m),
            Tuple.Create("AmbienceVolume", UiLoc.T("AmbienceVolume (0–1)", "环境音量 (0–1)", "環境音量 (0–1)"), 0.5m) })
            Number(audio, ini, Client.Prefs, vol.Item1, vol.Item2, vol.Item3, 0, 1, 2);
        Bool(audio, ini, Client.Prefs, "soundenabled", UiLoc.T("Enable Sound", "开启声音", "開啟聲音"), true);
        Bool(audio, ini, Client.Prefs, "soundeffects", UiLoc.T("Sound Effects", "音效", "音效"), true);
        Bool(audio, ini, Client.Prefs, "musicenabled", UiLoc.T("Music", "背景音乐", "背景音樂"), true);
        Bool(audio, ini, Client.Prefs, "loopmusic", UiLoc.T("Loop Music", "循环播放音乐", "循環播放音樂"), true);
        Bool(audio, ini, Client.Prefs, "ambientenabled", UiLoc.T("Ambient Sounds", "环境音效", "環境音效"), true);
        Bool(audio, ini, Client.Prefs, "soundinbackground", UiLoc.T("Sound in Background", "后台播放声音", "背景播放聲音"), false);
        var ui = Page(tabs, UiLoc.T("Interface", "界面", "介面"));
        Choice(ui, ini, "CursorMode", UiLoc.T("Mouse cursor", "鼠标指针模式", "滑鼠游標模式"), new[] { UiLoc.T("Hardware", "硬件指针", "硬體游標"), UiLoc.T("Software", "软件指针", "軟體游標") }, 0);
        Row(ui, "", new Label { Text = UiLoc.T(
            "Both modes use the WoW metal glove and interaction icons.\nRestart the client after saving.",
            "两种模式均使用魔兽世界原版铁手套与交互指针。\n保存后重启客户端生效。",
            "兩種模式皆使用魔獸世界原版鐵手套與互動游標。\n儲存後重啟客戶端生效。"), AutoSize = true });
        Slider(ui, ini, "CameraMouseSensitivity", UiLoc.T("Camera sensitivity (left/right drag)", "镜头灵敏度（鼠标拖动）", "鏡頭靈敏度（滑鼠拖曳）"), 1m, .25m, 3m);
        Slider(ui, ini, "MouseCursorScale", UiLoc.T("Metal glove size", "指针大小", "游標大小"), 1m, .5m, 2m);
        Number(ui, ini, Client.Prefs, "UIScale", UiLoc.T("UI scale", "界面缩放", "介面縮放"), 1, 0.75m, 1.5m, 2);
        Choice(ui, ini, "NameplateMode", UiLoc.T("Nameplates", "姓名板显示", "血條名條顯示"), new[] {
            UiLoc.T("All", "全部", "全部"),
            UiLoc.T("None", "无", "無"),
            UiLoc.T("Quest NPCs", "任务 NPC", "任務 NPC"),
            UiLoc.T("Interactable NPCs", "可交互 NPC", "可互動 NPC") }, 0);
        foreach (var opt in new[] {
            Tuple.Create("autolootdefault", UiLoc.T("Auto Loot", "自动拾取", "自動拾取"), false),
            Tuple.Create("lootundermouse", UiLoc.T("Open Loot at Mouse", "在鼠标位置打开拾取窗口", "在滑鼠位置開啟拾取視窗"), false),
            Tuple.Create("showtargetoftarget", UiLoc.T("Show Target of Target", "显示目标的目标", "顯示目標的目標"), true),
            Tuple.Create("playerstatustext", UiLoc.T("Show Health/Resource Numbers", "显示生命值与资源数值", "顯示生命值與資源數值"), true),
            Tuple.Create("statustextpercentage", UiLoc.T("Show Health/Resource Percentage", "以百分比显示生命值与资源", "以百分比顯示生命值與資源"), false),
            Tuple.Create("actionbar3", UiLoc.T("Bottom Left Action Bar", "左下方动作条", "左下方快捷列"), true),
            Tuple.Create("actionbar4", UiLoc.T("Bottom Right Action Bar", "右下方动作条", "右下方快捷列"), true),
            Tuple.Create("actionbar5", UiLoc.T("Right Action Bar", "右侧动作条", "右側快捷列"), true),
            Tuple.Create("actionbar6", UiLoc.T("Right Action Bar 2", "右侧动作条 2", "右側快捷列 2"), true),
            Tuple.Create("alwaysshowactionbars", UiLoc.T("Always Show Action Bars", "始终显示动作条空栏位", "始終顯示快捷列空欄位"), false),
            Tuple.Create("FirstPersonImmersion", UiLoc.T("First-Person Immersion", "第一人称沉浸视角", "第一人稱沉浸視角"), false),
            Tuple.Create("FirstPersonHelmetView", UiLoc.T("First-Person 3D Helmet", "第一人称显示 3D 头盔", "第一人稱顯示 3D 頭盔"), false),
            Tuple.Create("NpcAndPlayerCollision", UiLoc.T("NPC & Player Collision", "与 NPC 和玩家开启碰撞", "與 NPC 與玩家開啟碰撞"), false) })
            Bool(ui, ini, Client.Prefs, opt.Item1, opt.Item2, opt.Item3);
        Number(ui, ini, Client.Prefs, "TooltipScale", UiLoc.T("Tooltip scale", "鼠标提示缩放", "滑鼠提示縮放"), 1, 0.5m, 1.5m, 2);
        // Same names and defaults as the client's world options (WowClientPreferences.cpp).
        foreach (var option in new[] {
            Tuple.Create("tooltipatcursor", UiLoc.T("Tooltip at the cursor", "鼠标提示跟随指针", "滑鼠提示跟隨游標"), false),
            Tuple.Create("alwayscompareitems", UiLoc.T("Always compare items", "始终对比装备", "始終比較裝備"), false),
            Tuple.Create("showcooldowntime", UiLoc.T("Show cooldown numbers", "显示冷却时间数字", "顯示冷卻時間數字"), false),
            Tuple.Create("instantquesttext", UiLoc.T("Instant quest text", "快速显示任务文本", "快速顯示任務文字"), true),
            Tuple.Create("autoquestwatch", UiLoc.T("Track newly accepted quests", "自动追踪新接取的任务", "自動追蹤新接取的任務"), true),
            Tuple.Create("autotrackzonequests", UiLoc.T("Track every quest of the current zone", "自动追踪当前区域所有任务", "自動追蹤目前區域所有任務"), false),
            Tuple.Create("autosellgrey", UiLoc.T("Sell grey items at vendors", "访问商人时自动出售灰色物品", "造訪商人時自動出售灰色物品"), false),
            Tuple.Create("autorepair", UiLoc.T("Repair everything at armorers", "访问修装NPC时自动修理装备", "造訪修裝NPC時自動修理裝備"), false),
            Tuple.Create("chatbubbles", UiLoc.T("Chat bubbles", "聊天气泡", "聊天氣泡"), true),
            Tuple.Create("chatbubblesparty", UiLoc.T("Party chat bubbles", "小队聊天气泡", "隊伍聊天氣泡"), false),
            Tuple.Create("floatingcombattextdamage", UiLoc.T("Floating combat text: damage", "浮动战斗文字：伤害", "浮動戰鬥文字：傷害"), true),
            Tuple.Create("combattextsum", UiLoc.T("Combat text: sum numbers", "战斗文字：合并伤害数字", "戰鬥文字：合併傷害數字"), false),
            Tuple.Create("nameplateshowenemies", UiLoc.T("Nameplates: enemies", "姓名板：敌方", "名條：敵方"), true),
            Tuple.Create("nameplateshowfriends", UiLoc.T("Nameplates: friends", "姓名板：友方", "名條：友方"), true),
            Tuple.Create("unitnamenpc", UiLoc.T("Names: all NPCs", "名称：全部 NPC", "名稱：全部 NPC"), false),
            Tuple.Create("unitnameinteractablenpc", UiLoc.T("Names: interactable NPCs", "名称：可交互 NPC", "名稱：可互動 NPC"), true),
            Tuple.Create("unitnamemonster", UiLoc.T("Names: monsters", "名称：怪物", "名稱：怪物"), true),
            Tuple.Create("unitnamefriendlyplayername", UiLoc.T("Names: friendly players", "名称：友方玩家", "名稱：友方玩家"), true),
            Tuple.Create("unitnameenemyplayername", UiLoc.T("Names: enemy players", "名称：敌方玩家", "名稱：敵方玩家"), true),
            Tuple.Create("unitnamenoncombatcreaturename", UiLoc.T("Names: critters and companions", "名称：小动物与宠物", "名稱：小動物與夥伴"), true),
            Tuple.Create("showquestlevel", UiLoc.T("Show quest level", "显示任务等级", "顯示任務等級"), true),
            Tuple.Create("showallspellranks", UiLoc.T("Spellbook: show all spell ranks", "法术书：显示所有技能等级", "法術書：顯示所有技能等級"), true),
            Tuple.Create("nativequesttracker", UiLoc.T("Classic native objective tracker", "经典原生任务追踪器", "經典原生任務追蹤器"), false),
            Tuple.Create("holdtorecast", UiLoc.T("Held action key casts again when ready", "按住快捷键连续施放", "按住快速鍵連續施放"), true),
            Tuple.Create("combattextsumheals", UiLoc.T("Combat text: sum heals received", "战斗文字：合并收到的治疗", "戰鬥文字：合併收到的治療"), false),
            Tuple.Create("combattextresource", UiLoc.T("Combat text: resource gains", "战斗文字：显示资源回复", "戰鬥文字：顯示資源回復"), true),
            Tuple.Create("moviesubtitles", UiLoc.T("Movie subtitles", "开场动画字幕", "開場動畫字幕"), true),
            Tuple.Create("showhelm", UiLoc.T("Show helm", "显示头盔", "顯示頭盔"), true),
            Tuple.Create("showcloak", UiLoc.T("Show cloak", "显示披风", "顯示披風"), true),
            Tuple.Create("headlook", UiLoc.T("Character looks at target / camera direction", "角色头部转向目标 / 镜头方向", "角色頭部轉向目標 / 鏡頭方向"), true),
            Tuple.Create("satelliterecord", UiLoc.T("Record Satellite v2 map tiles while playing", "游玩时录制卫星 v2 地图图块", "遊玩時錄製衛星 v2 地圖圖塊"), true) })
            Bool(ui, ini, Client.Prefs, option.Item1, option.Item2, option.Item3);
        var experimental = Page(tabs, UiLoc.T("Experimental", "实验功能", "實驗功能"));
        Row(experimental, "", new Label { Text = UiLoc.T(
            "The same switches as Options > Experimental in game.\nIf a test leaves the game unusable, turn it off here.\nVR always starts off: switch it on in game (Ctrl+Shift+V or Options).",
            "与游戏内「选项 > 实验功能」完全同步。\n若开启某项实验功能导致异常，可在此将其关闭。\nVR 启动时默认关闭，请在游戏内按 Ctrl+Shift+V 开启。",
            "與遊戲內「選項 > 實驗功能」完全同步。\n若開啟某項實驗功能導致異常，可在此將其關閉。\nVR 啟動時預設關閉，請在遊戲內按 Ctrl+Shift+V 開啟。"), AutoSize = true });
        foreach (var option in new[] {
            Tuple.Create("subtlenormals", UiLoc.T("Subtle surface normals from textures (Sobel)", "着色器微弱法线推算（Sobel）", "著色器微弱法線推算（Sobel）"), true),
            Tuple.Create("stonereliefwalls", UiLoc.T("Stone relief on walls", "石墙立体浮雕", "石牆立體浮雕"), true),
            Tuple.Create("stonereliefground", UiLoc.T("Stone relief on streets and ground", "街道与地面石块浮雕", "街道與地面石塊浮雕"), false),
            Tuple.Create("vrfirstperson", UiLoc.T("VR: first person only", "VR：仅第一人称", "VR：僅第一人稱"), true),
            Tuple.Create("hdcharacters", UiLoc.T("HD character model", "高清玩家角色模型", "高畫質玩家角色模型"), false),
            Tuple.Create("lootbeam", UiLoc.T("Loot beams", "战利品光柱", "戰利品光柱"), false),
            Tuple.Create("questsparkles", UiLoc.T("Sparkles on quest objects and gathering nodes", "任务物品与采集点闪光提示", "任務物品與採集點閃光提示"), true),
            Tuple.Create("ambientweather", UiLoc.T("Subtle zone atmosphere", "区域微弱大气氛围", "區域微弱大氣氛圍"), true),
            Tuple.Create("rootedstandup", UiLoc.T("Stand up before moving", "站起动画结束后再移动", "站起動畫結束後再移動"), false),
            Tuple.Create("realisticmoon", UiLoc.T("Realistic moon rise/set", "真实月亮升落", "真實月亮升落"), false),
            Tuple.Create("manualdof", UiLoc.T("Manual depth of field (test)", "手动景深（测试）", "手動景深（測試）"), false),
            Tuple.Create("sunrays", UiLoc.T("Sun rays and lens flare", "阳光光束与镜头光晕", "陽光光束與鏡頭光暈"), true),
            Tuple.Create("cumulusclouds", UiLoc.T("Realistic cumulus clouds", "真实 3D 积云", "真實 3D 積雲"), true),
            Tuple.Create("shortrangeao", UiLoc.T("Contact shadows (ambient occlusion)", "接触阴影（环境光遮蔽）", "接觸陰影（環境光遮蔽）"), true),
            Tuple.Create("portalculling", UiLoc.T("Original room and portal visibility", "原版室内与传送门裁剪", "原版室內與傳送門裁剪"), true),
            Tuple.Create("hidekeepbackdrop", UiLoc.T("Stone wall instead of the dark backdrop over Stormwind Keep", "以石墙替代暴风要塞上方的暗色山脉背景", "以石牆取代暴風要塞上方的暗色山脈背景"), true),
            Tuple.Create("extremeweather", UiLoc.T("Extreme weather", "极端天气", "極端天氣"), false),
            Tuple.Create("immersiveui", UiLoc.T("Immersive interface", "沉浸式自动隐藏界面", "沉浸式自動隱藏介面"), false),
            Tuple.Create("mountpreview", UiLoc.T("Mount preview in the dressing room", "试衣间支持坐骑预览", "試衣間支援坐騎預覽"), true),
            Tuple.Create("noautoretaliate", UiLoc.T("Do NOT attack back when attacked", "受攻击时不自动反击", "受攻擊時不自動反擊"), false),
            Tuple.Create("hdnpcs", UiLoc.T("NPC HD models", "NPC 高清模型", "NPC 高畫質模型"), false),
            Tuple.Create("hdplayers", UiLoc.T("Player HD models", "其他玩家高清模型", "其他玩家高畫質模型"), false),
            Tuple.Create("vrmousepointer", UiLoc.T("VR: aim with the mouse instead of the head", "VR：使用鼠标而非头部瞄准", "VR：使用滑鼠而非頭部瞄準"), false),
            Tuple.Create("vrdwellclick", UiLoc.T("VR: stare-to-click", "VR：凝视点击", "VR：凝視點擊"), false),
            Tuple.Create("stealthdetectrange", UiLoc.T("Show enemy detection range while stealthed", "潜行时显示敌人侦测范围", "潛行時顯示敵人偵測範圍"), false) })
            Bool(experimental, ini, Client.Prefs, option.Item1, option.Item2, option.Item3);
        {
            // Stealth look: one of four; the game stores it as three switches (none on = Shadow cloak).
            string[] lookKeys = { "stealthclassic", "stealthpredator", "stealthshadowonly" };
            var look = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList };
            look.Items.AddRange(new object[] {
                UiLoc.T("Shadow cloak (default)", "暗影斗篷（默认）", "暗影斗篷（預設）"),
                UiLoc.T("Classic", "经典原版", "經典原版"),
                UiLoc.T("Predator", "光学迷彩", "光學迷彩"),
                UiLoc.T("Shadow only", "仅地面影子", "僅地面影子") });
            look.SelectedIndex = 0;
            for (int i = 0; i < lookKeys.Length; ++i)
            {
                bool on;
                if (Boolean.TryParse(ini.Get(Client.Prefs, lookKeys[i], "False"), out on) && on) { look.SelectedIndex = i + 1; break; }
            }
            Row(experimental, UiLoc.T("Stealth look", "潜行外观样式", "潛行外觀樣式"), look);
            writers.Add(x => { for (int i = 0; i < lookKeys.Length; ++i) x.Set(Client.Prefs, lookKeys[i], look.SelectedIndex == i + 1 ? "True" : "False"); });
        }
        {
            // r395: camera style, one at a time (VR always starts off): Normal / Isometric / Don't Starve.
            // Isometric = isometriccamera; Don't Starve = isometriccamera + isodontstarve.
            var camera = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList };
            camera.Items.AddRange(new object[] {
                UiLoc.T("Normal (default)", "标准视角（默认）", "標準視角（預設）"),
                UiLoc.T("Isometric (Diablo-style)", "等距俯视角（暗黑风格）", "等距俯視角（暗黑風格）"),
                UiLoc.T("Don't Starve (top-down 2D look)", "饥荒风格（2D 俯视感）", "饑荒風格（2D 俯視感）") });
            bool iso, dontStarve;
            Boolean.TryParse(ini.Get(Client.Prefs, "isometriccamera", "False"), out iso);
            Boolean.TryParse(ini.Get(Client.Prefs, "isodontstarve", "False"), out dontStarve);
            camera.SelectedIndex = !iso ? 0 : dontStarve ? 2 : 1;
            Row(experimental, UiLoc.T("Camera style", "视角模式", "視角模式"), camera);
            writers.Add(x =>
            {
                x.Set(Client.Prefs, "isometriccamera", camera.SelectedIndex != 0 ? "True" : "False");
                x.Set(Client.Prefs, "isodontstarve", camera.SelectedIndex == 2 ? "True" : "False");
            });
        }
        Number(experimental, ini, Client.Prefs, "FocusTestDistance", UiLoc.T("Manual focus distance (m)", "手动对焦距离（米）", "手動對焦距離（公尺）"), 10, 0.5m, 100, 1);
        Number(experimental, ini, Client.Prefs, "FocusTestWidth", UiLoc.T("Manual sharp region (0–1)", "手动清晰范围 (0–1)", "手動清晰範圍 (0–1)"), 0.5m, 0, 1, 2);
        Slider(experimental, ini, "MoonScale", UiLoc.T("Moon size", "月亮大小", "月亮大小"), 2.5m, 1m, 5m);
        Slider(experimental, ini, "SunScale", UiLoc.T("Sun size", "太阳大小", "太陽大小"), 1m, 1m, 10m);
        var advanced = new TabPage(UiLoc.T("All settings (INI)", "全部设置 (INI)", "全部設定 (INI)")); tabs.TabPages.Add(advanced);
        raw.Multiline = true; raw.MaxLength = 0; raw.ScrollBars = ScrollBars.Both; raw.WordWrap = false; raw.Font = new Font("Consolas", 10); raw.Dock = DockStyle.Fill;
        raw.Text = String.Join(Environment.NewLine, ini.Lines); raw.TextChanged += delegate { if (!loading) rawEdited = true; }; advanced.Controls.Add(raw);
        status.Dock = DockStyle.Fill; status.AutoEllipsis = true; status.Text = Client.SettingsPath; layout.Controls.Add(status, 0, 2);
        var buttons = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.RightToLeft };
        var close = new Button { Text = UiLoc.T("Close", "关闭", "關閉"), AutoSize = true }; close.Click += delegate { Close(); }; buttons.Controls.Add(close);
        var save = new Button { Text = UiLoc.T("Save", "保存", "儲存"), AutoSize = true }; save.Click += delegate { Save(tabs.SelectedTab == advanced); }; buttons.Controls.Add(save);
        var safe = new Button { Text = UiLoc.T("Safe video: 1080p", "安全视频模式：1080p", "安全影像模式：1080p"), AutoSize = true };
        safe.Click += delegate { mode.SelectedIndex = 2; resolution.Text = "1920 x 1080"; tabs.SelectedIndex = 0; status.Text = UiLoc.T("Safe display selected. Press Save to apply at next launch.", "已切换至安全显示模式，点击保存并在下次启动时生效。", "已切換至安全顯示模式，點擊儲存並在下次啟動時生效。"); }; buttons.Controls.Add(safe);
        layout.Controls.Add(buttons, 0, 3);
        saveButton = save;
        gate = new Mutex(false, Client.SessionName);
        TryAcquireGate();
        if (!ownsGate) { save.Enabled = false; status.Text = UiLoc.T("Waiting for the client to close... changes are kept and saved automatically once it has.", "正在等待客户端关闭……关闭后将自动保存所有修改。", "正在等待客戶端關閉……關閉後將自動儲存所有修改。"); }
        // Live saving: every change is written within about a second. If the client (or
        // another Settings window) holds the settings, keep retrying until it closes.
        try { lastSavedText = BuildIniText(); } catch (Exception) { lastSavedText = null; }
        liveSave = new System.Windows.Forms.Timer { Interval = 1000 };
        liveSave.Tick += delegate { LiveSaveTick(); };
        if (!preview) liveSave.Start();
        loading = false;
    }
    Button saveButton;
    System.Windows.Forms.Timer liveSave;
    string lastSavedText;
    bool TryAcquireGate()
    {
        if (ownsGate) return true;
        try { ownsGate = gate.WaitOne(0); } catch (AbandonedMutexException) { ownsGate = true; }
        if (ownsGate && saveButton != null && !saveButton.IsDisposed) saveButton.Enabled = true;
        return ownsGate;
    }
    // Same result as Save on the normal tabs, as INI text, without writing anything.
    string BuildIniText()
    {
        var ini = Ini.Load(Client.SettingsPath);
        string[] parts = resolution.Text.ToLowerInvariant().Split('x'); int w, h;
        if (parts.Length != 2 || !Int32.TryParse(parts[0].Trim(), out w) || !Int32.TryParse(parts[1].Trim(), out h)) throw new InvalidOperationException("Enter a resolution such as 1920 x 1080.");
        if (mode.SelectedIndex == 1) { w = Screen.PrimaryScreen.Bounds.Width; h = Screen.PrimaryScreen.Bounds.Height; }
        Client.SetDisplay(ini, w, h, mode.SelectedIndex);
        ini.Set(Client.Prefs, "DataSource", Client.DataFolder(data.Text));
        foreach (var write in writers) write(ini);
        return String.Join("\r\n", ini.Lines);
    }
    void LiveSaveTick()
    {
        if (loading || rawEdited || IsDisposed) return;
        string text;
        try { text = BuildIniText(); }
        catch (Exception ex) { status.Text = ex.Message; return; }
        if (!TryAcquireGate())
        {
            if (text != lastSavedText) status.Text = "Waiting for the client to close... your changes will be saved automatically.";
            return;
        }
        // Server data folders save themselves when changed (no-op otherwise).
        try { if (saveProfiles != null) saveProfiles(); } catch (Exception ex) { LogSettings("Server profiles not saved: " + ex.Message); }
        if (text == lastSavedText) return;
        try
        {
            new Ini(text).Save(Client.SettingsPath);
            lastSavedText = text;
            status.Text = UiLoc.T(
                "Saved automatically " + DateTime.Now.ToString("HH:mm:ss") + " - the client uses these settings at its next launch.",
                "已于 " + DateTime.Now.ToString("HH:mm:ss") + " 自动保存 — 下次启动客户端时生效。",
                "已於 " + DateTime.Now.ToString("HH:mm:ss") + " 自動儲存 — 下次啟動客戶端時生效。");
        }
        catch (Exception ex) { status.Text = "Could not save yet (" + ex.Message + "), retrying..."; LogSettings("Live save failed: " + ex); }
    }
    internal static void LogSettings(string line)
    {
        try
        {
            string dir = Path.Combine(Client.UserRoot, "Settings");
            Directory.CreateDirectory(dir);
            File.AppendAllText(Path.Combine(dir, "WowUnrealSettings.log"), DateTime.Now.ToString("s") + " " + line + "\r\n");
        }
        catch (Exception) { }
    }
    static string DistProcesses()
    {
        var names = new List<string>();
        foreach (var process in Process.GetProcesses())
        {
            try
            {
                string path = process.MainModule != null ? process.MainModule.FileName : null;
                if (path != null && path.StartsWith(Client.Root, StringComparison.OrdinalIgnoreCase) && process.Id != Process.GetCurrentProcess().Id)
                    names.Add(Path.GetFileName(path) + " (pid " + process.Id + ")");
            }
            catch (Exception) { }
            finally { process.Dispose(); }
        }
        return names.Count == 0 ? "none found" : String.Join(", ", names);
    }
    protected override void OnFormClosing(FormClosingEventArgs e)
    {
        if (!preview && !rawEdited && liveSave != null)
        {
            liveSave.Stop();
            // A folder typed into the server list is only committed when the cell is left.
            if (serverGrid != null) serverGrid.EndEdit();
            string text = null;
            try { text = BuildIniText(); } catch (Exception ex) { LogSettings("Close: settings not valid: " + ex.Message); }
            bool serversPending = false;
            try { serversPending = profilesPending != null && profilesPending(); } catch (Exception) { }
            // Server Data folders are saved even when nothing else changed (they were lost before).
            if ((text != null && text != lastSavedText) || serversPending)
            {
                // Try for a few seconds (the client may just be shutting down).
                var until = DateTime.Now.AddSeconds(6);
                while (!TryAcquireGate() && DateTime.Now < until) { Application.DoEvents(); Thread.Sleep(250); }
                bool saved = false; string reason = "the client or another Settings window still holds the settings (open from this folder: " + DistProcesses() + ")";
                if (ownsGate)
                {
                    try
                    {
                        if (text != null && text != lastSavedText) { new Ini(text).Save(Client.SettingsPath); lastSavedText = text; }
                        if (saveProfiles != null) saveProfiles();
                        saved = true;
                    }
                    catch (Exception ex) { reason = ex.Message; }
                }
                if (!saved)
                {
                    LogSettings("Close: could not save - " + reason);
                    var answer = MessageBox.Show("Your changes could not be saved:\n" + reason + "\n\nClose anyway and lose them?\n(Details: Settings\\WowUnrealSettings.log)",
                        "WowUnreal Settings", MessageBoxButtons.YesNo, MessageBoxIcon.Warning);
                    if (answer != DialogResult.Yes) { e.Cancel = true; liveSave.Start(); return; }
                }
            }
        }
        base.OnFormClosing(e);
    }
    void BuildServersPage(TableLayoutPanel page)
    {
        List<Dictionary<string, object>> profiles;
        try { profiles = Client.LoadProfiles(); }
        catch (Exception ex) { Row(page, "Saved servers", new Label { Text = "Could not read WowCredentials.json: " + ex.Message, AutoSize = true }); return; }
        var grid = new DataGridView
        {
            AllowUserToAddRows = false, AllowUserToDeleteRows = false, AllowUserToResizeRows = false, RowHeadersVisible = false,
            AutoSizeColumnsMode = DataGridViewAutoSizeColumnsMode.Fill, SelectionMode = DataGridViewSelectionMode.CellSelect,
            MultiSelect = false, Height = 300, Dock = DockStyle.Top, BackgroundColor = SystemColors.Window, BorderStyle = BorderStyle.FixedSingle
        };
        grid.Columns.Add(new DataGridViewTextBoxColumn { Name = "server", HeaderText = UiLoc.T("Server", "服务器", "伺服器"), ReadOnly = true, FillWeight = 40 });
        grid.Columns.Add(new DataGridViewTextBoxColumn { Name = "version", HeaderText = UiLoc.T("Game", "版本", "版本"), ReadOnly = true, FillWeight = 14 });
        grid.Columns.Add(new DataGridViewTextBoxColumn { Name = "data", HeaderText = UiLoc.T("Data folder (empty = default)", "数据文件夹（留空 = 默认）", "資料夾（留空 = 預設）"), FillWeight = 60 });
        grid.Columns.Add(new DataGridViewButtonColumn { Name = "browse", HeaderText = "", Text = UiLoc.T("Browse…", "浏览…", "瀏覽…"), UseColumnTextForButtonValue = true, FillWeight = 16 });
        grid.Columns.Add(new DataGridViewButtonColumn { Name = "clear", HeaderText = "", Text = UiLoc.T("Default", "默认", "預設"), UseColumnTextForButtonValue = true, FillWeight = 16 });
        var keys = new List<string>();
        foreach (var profile in profiles)
        {
            string key = Client.ServerKey(profile);
            if (keys.Contains(key)) { int existing = keys.IndexOf(key); if (Convert.ToString(grid.Rows[existing].Cells["data"].Value) == "") grid.Rows[existing].Cells["data"].Value = Client.ProfileText(profile, "data_path"); continue; }
            keys.Add(key);
            string alias = Client.ProfileText(profile, "alias"), address = Client.ProfileText(profile, "server") + ":" + Client.ProfileText(profile, "port");
            string version = Client.ProfileText(profile, "game_version");
            string versionName = version == "0" ? UiLoc.T("Vanilla", "经典旧世", "經典版") : version == "1" ? "TBC" : "WotLK";
            grid.Rows.Add(String.Equals(alias, Client.ProfileText(profile, "server"), StringComparison.OrdinalIgnoreCase) ? address : alias + "  (" + address + ")", versionName, Client.ProfileText(profile, "data_path"));
        }
        grid.CellContentClick += delegate(object sender, DataGridViewCellEventArgs e)
        {
            if (e.RowIndex < 0) return;
            var cell = grid.Rows[e.RowIndex].Cells["data"];
            if (e.ColumnIndex == grid.Columns["clear"].Index) { cell.Value = ""; return; }
            if (e.ColumnIndex != grid.Columns["browse"].Index) return;
            using (var picker = new FolderBrowserDialog { Description = UiLoc.T("Choose the WoW Data folder for this server", "选择此服务器对应的魔兽世界 Data 文件夹", "選擇此伺服器對應的魔獸世界 Data 資料夾"), SelectedPath = Convert.ToString(cell.Value) })
                if (picker.ShowDialog(this) == DialogResult.OK) cell.Value = picker.SelectedPath;
        };
        serverGrid = grid;
        int row = page.RowCount++; page.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        page.Controls.Add(grid, 0, row); page.SetColumnSpan(grid, 2);
        grid.Anchor = AnchorStyles.Left | AnchorStyles.Right | AnchorStyles.Top;
        Row(page, "", new Label { Text = profiles.Count == 0
            ? UiLoc.T("No saved servers yet. Log in to a server once; it appears here.", "尚未保存任何服务器。登录过一次服务器后将显示在此处。", "尚未儲存任何伺服器。登入過一次伺服器後將顯示於此。")
            : UiLoc.T(
                "The login screen always uses the default Data folder (Data / Display tab).\nAfter logging in to a server with its own folder, the client switches to it\n(music, textures, models and addons) before the realm list.",
                "登录界面始终使用默认 Data 文件夹（见「数据 / 显示」分页）。\n登录配置了独立目录的服务器后，客户端会在进入服务器列表前自动切换资源。",
                "登入畫面始終使用預設 Data 資料夾（見「資料 / 顯示」分頁）。\n登入配置了獨立目錄的伺服器後，客戶端會在進入伺服器列表前自動切換資源。"), AutoSize = true });
        profilesPending = delegate
        {
            for (int i = 0; i < keys.Count; ++i)
            {
                string raw = Convert.ToString(grid.Rows[i].Cells["data"].Value).Trim();
                string folder = raw == "" ? "" : Client.ServerDataFolder(raw);
                foreach (var profile in profiles)
                    if (Client.ServerKey(profile) == keys[i] && Client.ProfileText(profile, "data_path") != folder) return true;
            }
            return false;
        };
        saveProfiles = delegate
        {
            if (profiles.Count == 0) return;
            bool changed = false;
            for (int i = 0; i < keys.Count; ++i)
            {
                string raw = Convert.ToString(grid.Rows[i].Cells["data"].Value).Trim();
                string folder = raw == "" ? "" : Client.ServerDataFolder(raw);
                foreach (var profile in profiles)
                {
                    if (Client.ServerKey(profile) != keys[i] || Client.ProfileText(profile, "data_path") == folder) continue;
                    if (folder == "") profile.Remove("data_path"); else profile["data_path"] = folder;
                    changed = true;
                }
            }
            if (changed) Client.SaveProfiles(profiles);
        };
    }
    protected override void OnFormClosed(FormClosedEventArgs e) { StopLocation(); if (liveSave != null) { liveSave.Stop(); liveSave.Dispose(); } if (ownsGate) gate.ReleaseMutex(); if (gate != null) gate.Dispose(); base.OnFormClosed(e); }
    static TableLayoutPanel Page(TabControl tabs, string name)
    {
        var page = new TabPage(name); tabs.TabPages.Add(page);
        var rows = new TableLayoutPanel { Dock = DockStyle.Top, AutoSize = true, ColumnCount = 2, Padding = new Padding(10) };
        rows.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 46)); rows.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 54));
        page.AutoScroll = true; page.Controls.Add(rows); return rows;
    }
    static void Row(TableLayoutPanel table, string title, Control value)
    {
        int row = table.RowCount++; table.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        table.Controls.Add(new Label { Text = title, AutoSize = true, Padding = new Padding(0, 6, 0, 0), Margin = new Padding(3, 5, 3, 5) }, 0, row);
        value.Anchor = AnchorStyles.Left | AnchorStyles.Right; value.Margin = new Padding(3, 5, 3, 5); table.Controls.Add(value, 1, row);
    }
    CheckBox Bool(TableLayoutPanel rows, Ini ini, string section, string key, string title, bool fallback)
    {
        bool parsed; var box = new CheckBox { Checked = Boolean.TryParse(ini.Get(section, key, fallback.ToString()), out parsed) ? parsed : fallback };
        Row(rows, title, box); writers.Add(x => x.Set(section, key, box.Checked ? "True" : "False")); return box;
    }
    NumericUpDown Number(TableLayoutPanel rows, Ini ini, string section, string key, string title, decimal fallback, decimal min, decimal max, int digits = 0)
    {
        decimal n; if (!Decimal.TryParse(ini.Get(section, key, fallback.ToString(CultureInfo.InvariantCulture)), NumberStyles.Float, CultureInfo.InvariantCulture, out n)) n = fallback;
        var box = new NumericUpDown { Minimum = min, Maximum = max, DecimalPlaces = digits, Increment = digits > 0 ? 0.05m : 1, Value = Math.Max(min, Math.Min(max, n)) };
        Row(rows, title, box); writers.Add(x => x.Set(section, key, box.Value.ToString(CultureInfo.InvariantCulture))); return box;
    }
    void Slider(TableLayoutPanel rows, Ini ini, string key, string title, decimal fallback, decimal min, decimal max)
    {
        decimal value;
        if (!Decimal.TryParse(ini.Get(Client.Prefs, key, fallback.ToString(CultureInfo.InvariantCulture)), NumberStyles.Float, CultureInfo.InvariantCulture, out value)) value = fallback;
        var panel = new TableLayoutPanel { AutoSize = true, ColumnCount = 2, Dock = DockStyle.Fill };
        panel.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100)); panel.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 56));
        var slider = new TrackBar { Minimum = (int)(min * 100), Maximum = (int)(max * 100), Value = (int)(Math.Max(min, Math.Min(max, value)) * 100), TickFrequency = 25, SmallChange = 5, LargeChange = 25, Dock = DockStyle.Fill, AutoSize = false, Height = 35 };
        var label = new Label { AutoSize = true, Padding = new Padding(0, 7, 0, 0), Text = slider.Value + "%" };
        slider.ValueChanged += delegate { label.Text = slider.Value + "%"; };
        panel.Controls.Add(slider, 0, 0); panel.Controls.Add(label, 1, 0); Row(rows, title, panel);
        writers.Add(x => x.Set(Client.Prefs, key, (slider.Value / 100m).ToString(CultureInfo.InvariantCulture)));
    }
    ComboBox Choice(TableLayoutPanel rows, Ini ini, string key, string title, string[] choices, int fallback)
    {
        var box = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList }; box.Items.AddRange(choices);
        int n; if (!Int32.TryParse(ini.Get(Client.Prefs, key, fallback.ToString()), out n) || n < 0 || n >= choices.Length) n = fallback;
        box.SelectedIndex = n; Row(rows, title, box); writers.Add(x => x.Set(Client.Prefs, key, box.SelectedIndex.ToString())); return box;
    }
    void StopLocation()
    {
        if (locationTimeout != null) { locationTimeout.Stop(); locationTimeout.Dispose(); locationTimeout = null; }
        var watcher = locationWatcher; locationWatcher = null;
        if (watcher != null) { watcher.Stop(); watcher.Dispose(); }
        if (locateButton != null && !locateButton.IsDisposed) locateButton.Enabled = true;
    }
    void LocationUi(GeoCoordinateWatcher watcher, Action action)
    {
        if (IsDisposed || Disposing || !IsHandleCreated) return;
        try { BeginInvoke(new Action(delegate { if (!IsDisposed && !Disposing && locationWatcher == watcher) action(); })); }
        catch (InvalidOperationException) { } // Window closed while Windows supplied an update.
    }
    void FindLocation(NumericUpDown latitude, NumericUpDown longitude, CheckBox enabled, ComboBox source)
    {
        if (preview) return;
        StopLocation();
        try
        {
            locateButton.Enabled = false;
            status.Text = "Waiting for Windows location access. Your saved location is unchanged.";
            var watcher = new GeoCoordinateWatcher(GeoPositionAccuracy.Default);
            locationWatcher = watcher;
            watcher.PositionChanged += delegate(object sender, GeoPositionChangedEventArgs<GeoCoordinate> args)
            {
                var position = args.Position.Location;
                LocationUi(watcher, delegate
                {
                    if (position.IsUnknown || Double.IsNaN(position.Latitude) || Double.IsNaN(position.Longitude) ||
                        Double.IsInfinity(position.Latitude) || Double.IsInfinity(position.Longitude) ||
                        Math.Abs(position.Latitude) > 90 || Math.Abs(position.Longitude) > 180) return;
                    // Weather needs an area, not the most precise device coordinates.
                    latitude.Value = (decimal)Math.Round(position.Latitude, 2);
                    longitude.Value = (decimal)Math.Round(position.Longitude, 2);
                    enabled.Checked = true; source.SelectedIndex = 1;
                    StopLocation();
                    status.Text = "Windows location found. Press Save to use local weather at the next game launch.";
                });
            };
            watcher.StatusChanged += delegate(object sender, GeoPositionStatusChangedEventArgs args)
            {
                LocationUi(watcher, delegate
                {
                    if (watcher.Permission == GeoPositionPermission.Denied || args.Status == GeoPositionStatus.Disabled)
                    {
                        StopLocation();
                        status.Text = "Location is disabled or denied. Open Windows location permissions, or enter coordinates manually.";
                    }
                });
            };
            locationTimeout = new System.Windows.Forms.Timer { Interval = 30000 };
            locationTimeout.Tick += delegate { StopLocation(); status.Text = "Windows could not provide a location. Saved coordinates are unchanged; try again or enter them manually."; };
            locationTimeout.Start();
            watcher.Start(false); // Do not suppress Windows permission UI; never bypass a denial.
        }
        catch (Exception ex) { StopLocation(); status.Text = "Windows location unavailable: " + ex.Message; }
    }
    internal void SelectPreviewTab(string name)
    {
        if (!preview) return;
        foreach (var tabs in Controls.OfType<TableLayoutPanel>().SelectMany(x => x.Controls.OfType<TabControl>()))
            foreach (TabPage page in tabs.TabPages) if (page.Text == name) tabs.SelectedTab = page;
    }
    void Save(bool advanced)
    {
        try
        {
            if (!TryAcquireGate()) { status.Text = "The client is still running (open from this folder: " + DistProcesses() + "). Close it; Save retries automatically."; return; }
            if (rawEdited && !advanced) throw new InvalidOperationException("The INI text was edited. Save from the All settings tab, or reopen Settings before using the other tabs.");
            var ini = advanced ? new Ini(raw.Text) : Ini.Load(Client.SettingsPath);
            if (!advanced)
            {
                string[] parts = resolution.Text.ToLowerInvariant().Split('x'); int w, h;
                if (parts.Length != 2 || !Int32.TryParse(parts[0].Trim(), out w) || !Int32.TryParse(parts[1].Trim(), out h)) throw new InvalidOperationException("Enter a resolution such as 1920 x 1080.");
                if (mode.SelectedIndex == 1) { w = Screen.PrimaryScreen.Bounds.Width; h = Screen.PrimaryScreen.Bounds.Height; }
                Client.SetDisplay(ini, w, h, mode.SelectedIndex);
                ini.Set(Client.Prefs, "DataSource", Client.DataFolder(data.Text));
                foreach (var write in writers) write(ini);
                if (saveProfiles != null) saveProfiles();
            }
            else
            {
                int w, h, m;
                if (!Int32.TryParse(ini.Get(Client.Video,"ResolutionSizeX",""),out w) || !Int32.TryParse(ini.Get(Client.Video,"ResolutionSizeY",""),out h) || !Int32.TryParse(ini.Get(Client.Video,"FullscreenMode",""),out m)) throw new InvalidOperationException("INI must contain a valid display resolution/mode.");
                Client.SetDisplay(ini,w,h,m);
                Client.DataFolder(ini.Get(Client.Prefs,"DataSource",""));
            }
            ini.Save(Client.SettingsPath);
            lastSavedText = String.Join("\r\n", ini.Lines);
            // Reload every control from disk; avoids stale tabs overwriting raw edits.
            MessageBox.Show(UiLoc.T(
                "Saved. The client will use these settings at its next launch.",
                "已保存。下次启动客户端时将应用这些设置。",
                "已儲存。下次啟動客戶端時將套用這些設定。"), UiLoc.T("WowUnreal Settings", "WowUnreal 设置", "WowUnreal 設定"), MessageBoxButtons.OK, MessageBoxIcon.Information);
            Close();
        }
        catch (Exception ex) { status.Text = ex.Message; }
    }
}
