// Fallout 4 Online launcher (GPL-3.0, part of the Fallout 4 Online fork of F4Multiplayer).
// Plain C# 5 / WinForms on .NET Framework 4.8, which every Windows 10/11 PC has: it is compiled with the csc.exe that
// ships in Windows (build.cmd), so nothing is installed.
// It sits beside Game\ (a copy of Fallout 4 with F4SE) and MO2\ (a portable Mod Organizer 2). Before each launch it
// points MO2 at this folder, keeps the profile to the online mods only, writes the mod's ini (name, host or join) and
// starts the game through MO2's F4SE entry. No password or key is stored in this source.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Windows.Forms;
using Microsoft.Win32;

[assembly: System.Reflection.AssemblyTitle("Fallout 4 Online")]
[assembly: System.Reflection.AssemblyProduct("Fallout 4 Online")]
[assembly: System.Reflection.AssemblyVersion("0.4.7.0")]

namespace Fallout4Online
{
	static class Program
	{
		[STAThread]
		static void Main(string[] a_args)
		{
			// 0.4.6: anything that goes wrong is written to launcher-log.txt beside the exe and shown, never a silent exit.
			AppDomain.CurrentDomain.UnhandledException += (s, e) => Fail(e.ExceptionObject as Exception);
			Application.ThreadException += (s, e) => Fail(e.Exception);
			Application.SetUnhandledExceptionMode(UnhandledExceptionMode.CatchException);
			Log("start v0.4.7, args: " + string.Join(" ", a_args));
			Application.EnableVisualStyles();
			Application.SetCompatibleTextRenderingDefault(false);
			bool setup = false, menu = (Control.ModifierKeys & Keys.Shift) != 0;  // hold Shift (or --menu) to stay in the launcher
			foreach (var arg in a_args) {
				if (arg.Equals("--setup", StringComparison.OrdinalIgnoreCase)) setup = true;
				if (arg.Equals("--menu", StringComparison.OrdinalIgnoreCase)) menu = true;
			}
			try { Application.Run(new MainForm(setup, !menu)); }
			catch (Exception e) { Fail(e); }
		}

		internal static void Log(string a_line)
		{
			try { File.AppendAllText(Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "launcher-log.txt"), DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss") + "  " + a_line + "\r\n"); }
			catch { }
		}

		static void Fail(Exception a_error)
		{
			Log("ERROR " + a_error);
			try { MessageBox.Show("The Fallout 4 Online launcher hit an error and has to close:\r\n\r\n" + (a_error == null ? "unknown" : a_error.Message) + "\r\n\r\nThe details are in launcher-log.txt next to the launcher.", "Fallout 4 Online"); }
			catch { }
			Environment.Exit(1);
		}
	}

	partial class MainForm : Form
	{
		readonly string root = AppDomain.CurrentDomain.BaseDirectory.TrimEnd('\\');
		string Mo2 { get { return Path.Combine(root, "MO2"); } }
		string GameDir { get { return Path.Combine(root, "Game"); } }
		string ModIni { get { return Path.Combine(Mo2, @"overwrite\F4SE\Plugins\F4Multiplayer.ini"); } }
				string Settings { get { return Path.Combine(root, "launcher-settings.ini"); } }
		const string PROFILE = "Fallout 4 Online";
		const string VERSION = "0.4.7";
		static readonly string[] MODS = { "Fallout 4 Online", "Address Library for F4SE Plugins", "Addictol" };  // top wins in MO2

		// 0.4.6: mods every player of the server has. Their authors hand them out on Nexus Mods only, so setup opens their
		// pages and takes the downloads from the Downloads folder like F4SE's. A content mod (.esp/.esm) has to be in every
		// game of a session, or what it changes differs between the games. Addictol (GPL) ships in the installer.
		class Extra
		{
			public readonly string Folder, Id, Marker, Hint; public readonly string[] Plugins, Keys;
			public Extra(string a_folder, string a_id, string a_marker, string a_hint, string[] a_plugins, params string[] a_keys)
			{ Folder = a_folder; Id = a_id; Marker = a_marker; Hint = a_hint; Plugins = a_plugins; Keys = a_keys; }
			public string Page { get { return "https://www.nexusmods.com/fallout4/mods/" + Id + "?tab=files"; } }
		}
		static readonly Extra[] EXTRAS = {
			new Extra("High FPS Physics Fix", "44798", "HighFPSPhysicsFix.dll", "the main file", new string[0], "high fps physics", "highfpsphysics", "-44798-", " 44798 "),
			new Extra("Unofficial Fallout 4 Patch", "4598", "Unofficial Fallout 4 Patch.esp", "the main file", new[] { "Unofficial Fallout 4 Patch.esp" }, "unofficial fallout 4 patch", "ufo4p", "-4598-", " 4598 "),
			new Extra("Previsibines Repair Pack", "46403", "PRP.esp", "the file for " + "1.11.240", new[] { "PPF.esm", "PRP.esp" }, "previsibines", "prp", "-46403-", " 46403 "),
			new Extra("Community Fixes Merged", "74945", "Community Fixes Merged.esp", "the main file", new[] { "Community Fixes Merged.esp" }, "community fixes merged", "-74945-", " 74945 "),
			new Extra("Weapon Debris Crash Fix", "48078", "WeaponDebrisCrashFix.dll", "the main file", new string[0], "weapondebriscrashfix", "weapon debris", "-48078-", " 48078 "),
			new Extra("Empty Vendor List Fix", "83252", "EmptyBarterMenuEngineBugFix.dll", "the main file", new string[0], "empty vendor list", "-83252-", " 83252 "),
			// Menus don't pause the game (the Pip-Boy, containers, the pause menu): the world goes on for you as it does for
			// your friends. The mod's own stop handling (GameStop) reads the UI's menu mode, which this keeps at zero.
			new Extra("FallSouls Unpaused Game Menus", "29119", "FallSouls.dll", "the main file", new string[0], "fallsouls", "unpaused game menus", "-29119-", " 29119 "),
		};
		// Load order of the extras' plugins (after the game's, the DLCs' and the Creation Club's, which the game loads itself).
		static readonly string[] PLUGIN_ORDER = { "Unofficial Fallout 4 Patch.esp", "Community Fixes Merged.esp", "PPF.esm", "PRP.esp" };

		readonly Label steam = new Label();
		readonly Label setup = new Label();
		readonly Label serverLabel = new Label();
		readonly Button setupButton = new Button();
		readonly System.Windows.Forms.Timer timer = new System.Windows.Forms.Timer();

		static readonly Color BACK = Color.FromArgb(13, 16, 22), PANEL = Color.FromArgb(22, 27, 36), LINE = Color.FromArgb(38, 45, 58),
			TEXT = Color.FromArgb(236, 239, 244), MUTED = Color.FromArgb(150, 158, 172), FAINT = Color.FromArgb(95, 103, 118),
			ACCENT = Color.FromArgb(245, 182, 40), GOLD = ACCENT, GOOD = Color.FromArgb(80, 210, 130), BAD = Color.FromArgb(255, 110, 110);
		readonly AccentButton mainButton = new AccentButton();

		// 0.4.5: the shortcut goes straight into the game. When everything is set up the launcher starts Steam if needed,
		// starts the game connected to the server and closes; the window only shows for setup (or with Shift / --menu).
		readonly bool autoConnect;
		bool waitingForSteam;
		DateTime steamStarted;
		// 0.4.7: the loading screen (Splash.cs) shows from the shortcut until the character stands in the world.
		Splash splash;

		public MainForm(bool a_autoSetup, bool a_autoConnect)
		{
			autoConnect = a_autoConnect;
			if (autoConnect && Ready()) { Opacity = 0; ShowInTaskbar = false; }  // straight in: no window flash
			Text = "Fallout 4 Online";
			try { Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath); } catch { }
			FormBorderStyle = FormBorderStyle.FixedSingle;
			MaximizeBox = false;
			StartPosition = FormStartPosition.CenterScreen;
			ClientSize = new Size(620, 440);
			BackColor = BACK;
			ForeColor = TEXT;
			Font = new Font("Segoe UI", 10f);
			DoubleBuffered = true;
			Paint += PaintBackground;

			// One action: connect to the group's server. Setup (copying Fallout 4, F4SE, Address Library) runs from the
			// same button until everything is there. Hosting and the game list stay in the game (F1).
			mainButton.Bounds = new Rectangle(40, 214, 540, 74);
			mainButton.Font = new Font("Segoe UI Semibold", 17f);
			mainButton.Click += delegate { MainClick(); };
			Controls.Add(mainButton);

			serverLabel.Bounds = new Rectangle(40, 158, 420, 22);
			serverLabel.ForeColor = MUTED;
			serverLabel.TextAlign = ContentAlignment.MiddleLeft;
			serverLabel.BackColor = Color.Transparent;
			serverLabel.Font = new Font("Segoe UI", 9.5f);
			Controls.Add(serverLabel);
			steam.Bounds = new Rectangle(380, 158, 200, 22);
			steam.TextAlign = ContentAlignment.MiddleRight;
			steam.BackColor = Color.Transparent;
			steam.Font = new Font("Segoe UI", 9.5f);
			Controls.Add(steam);

			setup.Bounds = new Rectangle(40, 300, 540, 46);
			setup.ForeColor = MUTED;
			setup.BackColor = Color.Transparent;
			setup.TextAlign = ContentAlignment.TopCenter;
			setup.Font = new Font("Segoe UI", 9.5f);
			Controls.Add(setup);

			// Only shown while setup waits for a download: lets the player pick a file that isn't in Downloads.
			setupButton.Text = "Finish setup";
			setupButton.Bounds = new Rectangle(180, 348, 260, 28);
			setupButton.FlatStyle = FlatStyle.Flat;
			setupButton.FlatAppearance.BorderColor = LINE;
			setupButton.BackColor = PANEL;
			setupButton.ForeColor = TEXT;
			setupButton.Font = new Font("Segoe UI", 9f);
			setupButton.Click += delegate { if (setupButton.Text == PICK_TEXT) PickDownload(); else StartSetup(true); };
			Controls.Add(setupButton);

			int x = 40;
			foreach (var item in new[] { "How to play", "Start a new character", "Import a character" }) {
				var link = new LinkLabel { Text = item, AutoSize = true, Location = new Point(x, 404), LinkColor = MUTED, ActiveLinkColor = ACCENT, LinkBehavior = LinkBehavior.HoverUnderline, BackColor = Color.Transparent, Font = new Font("Segoe UI", 9f) };
				var name = item;
				link.LinkClicked += delegate {
					if (name == "How to play") { var file = Path.Combine(root, "HOW TO PLAY.txt"); if (File.Exists(file)) Process.Start(file); }
					else if (name == "Start a new character") NewCharacterClick();
					else ImportCharacter();
				};
				Controls.Add(link);
				x += TextRenderer.MeasureText(item, link.Font).Width + 18;
			}
			var version = new Label { Text = "v" + VERSION, AutoSize = false, Bounds = new Rectangle(480, 404, 100, 20), TextAlign = ContentAlignment.TopRight, ForeColor = FAINT, BackColor = Color.Transparent, Font = new Font("Segoe UI", 9f) };
			Controls.Add(version);

			timer.Interval = 2000;
			timer.Tick += delegate { Refresh2(); UpdateMain(); };
			timer.Start();
			Refresh2();
			UpdateMain();
			// 0.4.7: an update first (Updater.cs), and the crash reports of earlier crashes go to the server meanwhile.
			CleanOldLauncher();
			Shown += delegate {
				Splash.ForgetNewCharacter();  // a request the game never read (closed early) mustn't surprise a later start
				if (autoConnect && Ready() && ServerAddress().Length > 0) {
					splash = new Splash();
					splash.SetStep(0, null, null);
					splash.Note = HasSaves() ? Splash.NOTE_SAVED : Splash.NOTE_NEW;
					splash.NewCharacter = HasSaves() ? 1 : 0;  // with no save the game starts a new character anyway
					splash.Show();
				}
				var missing = MissingExtra();
				Program.Log("window shown; ready: " + Ready() + (missing == null ? "" : ", first missing mod: " + missing.Folder));
				SendCrashReports();
				CheckForUpdate(delegate {
					if (autoConnect && Ready()) AutoConnect();
					else if (a_autoSetup || autoConnect) { StartSetup(false); UpdateMain(); }
					else { Refresh2(); UpdateMain(); }
				});
			};
		}

		protected override void OnHandleCreated(EventArgs e)
		{
			base.OnHandleCreated(e);
			try { int on = 1; DwmSetWindowAttribute(Handle, 20, ref on, 4); } catch { }  // dark title bar (Windows 10 2004+ / 11)
		}

		[System.Runtime.InteropServices.DllImport("dwmapi.dll")]
		static extern int DwmSetWindowAttribute(IntPtr a_hwnd, int a_attribute, ref int a_value, int a_size);

		void PaintBackground(object a_sender, PaintEventArgs e)
		{
			var g = e.Graphics;
			g.SmoothingMode = System.Drawing.Drawing2D.SmoothingMode.AntiAlias;
			g.TextRenderingHint = System.Drawing.Text.TextRenderingHint.ClearTypeGridFit;
			// header band: a dark gradient with faint scanlines and an amber rule
			var header = new Rectangle(0, 0, ClientSize.Width, 140);
			using (var brush = new System.Drawing.Drawing2D.LinearGradientBrush(header, Color.FromArgb(24, 30, 40), BACK, 90f)) g.FillRectangle(brush, header);
			using (var line = new Pen(Color.FromArgb(10, 255, 255, 255))) for (int y = 0; y < 140; y += 4) g.DrawLine(line, 0, y, ClientSize.Width, y);
			using (var glow = new System.Drawing.Drawing2D.LinearGradientBrush(new Rectangle(0, 138, ClientSize.Width, 2), Color.FromArgb(0, ACCENT), ACCENT, 0f)) {
				var blend = new System.Drawing.Drawing2D.ColorBlend(3);
				blend.Colors = new[] { Color.FromArgb(0, ACCENT), ACCENT, Color.FromArgb(0, ACCENT) };
				blend.Positions = new[] { 0f, .5f, 1f };
				glow.InterpolationColors = blend;
				g.FillRectangle(glow, 0, 138, ClientSize.Width, 2);
			}
			using (var small = new Font("Segoe UI Semibold", 9f))
			using (var brush = new SolidBrush(ACCENT)) g.DrawString("CO-OP  WASTELAND", small, brush, 40, 38);
			using (var big = new Font("Segoe UI", 30f, FontStyle.Bold))
			using (var brush = new SolidBrush(TEXT)) g.DrawString("FALLOUT 4 ONLINE", big, brush, 34, 56);
			// server card behind the server and Steam lines
			var card = new Rectangle(28, 150, ClientSize.Width - 56, 38);
			using (var path = Rounded(card, 10))
			using (var fill = new SolidBrush(PANEL))
			using (var pen = new Pen(LINE)) { g.FillPath(fill, path); g.DrawPath(pen, path); }
			// footer rule
			using (var pen = new Pen(LINE)) g.DrawLine(pen, 40, 392, ClientSize.Width - 40, 392);
		}

		internal static System.Drawing.Drawing2D.GraphicsPath Rounded(Rectangle a_rect, int a_radius)
		{
			var path = new System.Drawing.Drawing2D.GraphicsPath();
			int d = a_radius * 2;
			path.AddArc(a_rect.X, a_rect.Y, d, d, 180, 90);
			path.AddArc(a_rect.Right - d, a_rect.Y, d, d, 270, 90);
			path.AddArc(a_rect.Right - d, a_rect.Bottom - d, d, d, 0, 90);
			path.AddArc(a_rect.X, a_rect.Bottom - d, d, d, 90, 90);
			path.CloseFigure();
			return path;
		}

		bool Ready()
		{
			return File.Exists(Path.Combine(GameDir, "Fallout4.exe")) && File.Exists(Path.Combine(GameDir, "f4se_loader.exe")) && File.Exists(Path.Combine(GameDir, F4SE_DLL))
				&& File.Exists(Path.Combine(AddressDir, ADDRESS_BIN)) && unpacking == null && MissingExtra() == null;
		}

		// The one button: Connect when everything is there, otherwise it runs (or shows) the setup.
		void UpdateMain()
		{
			bool ready = Ready();
			if (ready) { mainButton.Text = "CONNECT TO SERVER"; mainButton.Enabled = true; }
			else if (copying || unpacking != null) { mainButton.Text = "SETTING UP..."; mainButton.Enabled = false; }
			else if (setupRunning) { mainButton.Text = "WAITING FOR DOWNLOADS..."; mainButton.Enabled = false; }
			else { mainButton.Text = "FINISH SETUP"; mainButton.Enabled = true; }
			setupButton.Visible = !ready && setupButton.Text == PICK_TEXT;
			mainButton.Invalidate();
		}

		// Starts Steam if it isn't running, waits for it, then starts the game connected to the server and closes.
		void AutoConnect()
		{
			if (ServerAddress().Length == 0) { ShowWindow(); return; }
			if (Process.GetProcessesByName("steam").Length == 0) {
				if (!waitingForSteam) {
					waitingForSteam = true;
					steamStarted = DateTime.Now;
					if (splash != null) splash.SetStep(1, null, "Sign in to Steam if it asks: the game starts by itself after.");
					else { Opacity = 1; ShowInTaskbar = true; }
					setup.Text = "Starting Steam... the game starts by itself once you are signed in.";
					setup.ForeColor = MUTED;
					mainButton.Text = "STARTING STEAM..."; mainButton.Enabled = false;
					Open("steam://open/main");
					var wait = new System.Windows.Forms.Timer { Interval = 1000 };
					wait.Tick += delegate {
						if (Process.GetProcessesByName("steam").Length > 0 && (DateTime.Now - steamStarted).TotalSeconds > 12) { wait.Stop(); waitingForSteam = false; AutoConnect(); }
						else if ((DateTime.Now - steamStarted).TotalSeconds > 120) { wait.Stop(); waitingForSteam = false; setup.Text = "Steam didn't start. Start Steam, then click Connect to Server."; UpdateMain(); ShowWindow(); }
					};
					wait.Start();
				}
				return;
			}
			try { File.Delete(Splash.StateFile); } catch { }
			if (splash != null) splash.Cover(true);  // over Mod Organizer's start too
			if (!Launch()) ShowWindow();
			else if (splash == null) Close();
			else WatchGame();
		}

		// This copy's own saves (MO2's profile keeps them): none means the game starts a new character.
		bool HasSaves()
		{
			try {
				var saves = Path.Combine(Mo2, @"profiles\" + PROFILE + @"\saves");
				return Directory.Exists(saves) && Directory.GetFiles(saves, "*.fos").Length > 0;
			} catch { return true; }
		}

		// Mod Organizer only starts the game here: its windows (the "locked while running" box) never show.
		[System.Runtime.InteropServices.DllImport("user32.dll", EntryPoint = "ShowWindow")]
		static extern bool ShowWindowNative(IntPtr a_window, int a_command);
		[System.Runtime.InteropServices.DllImport("user32.dll")]
		static extern bool EnumWindows(EnumWindowsProc a_callback, IntPtr a_param);
		[System.Runtime.InteropServices.DllImport("user32.dll")]
		static extern uint GetWindowThreadProcessId(IntPtr a_window, out uint a_process);
		[System.Runtime.InteropServices.DllImport("user32.dll")]
		static extern bool IsWindowVisible(IntPtr a_window);
		delegate bool EnumWindowsProc(IntPtr a_window, IntPtr a_param);

		static void HideMo2()
		{
			try {
				var ids = new HashSet<uint>();
				foreach (var p in Process.GetProcessesByName("ModOrganizer")) { ids.Add((uint)p.Id); p.Dispose(); }
				if (ids.Count == 0) return;
				EnumWindows(delegate (IntPtr w, IntPtr x) {
					uint id;
					GetWindowThreadProcessId(w, out id);
					if (ids.Contains(id) && IsWindowVisible(w)) ShowWindowNative(w, 0);  // SW_HIDE
					return true;
				}, IntPtr.Zero);
			} catch { }
		}

		// The launcher's own window instead of the loading screen (no server set, Steam or the game didn't start).
		void ShowWindow()
		{
			if (splash != null) { splash.Close(); splash = null; }
			Opacity = 1; ShowInTaskbar = true;
			WindowState = FormWindowState.Normal;
			Activate();
		}

		// After the start: the loading screen follows the game (the plugin's F4Online-launch.txt) and fades once the
		// character is in the world, then the launcher closes. If the game closes first, the launcher's window comes back.
		void WatchGame()
		{
			var started = DateTime.Now;
			DateTime gameSeen = DateTime.MinValue, inWorld = DateTime.MinValue;
			string last = "";
			splash.SetStep(2, null, null);
			var watch = new System.Windows.Forms.Timer { Interval = 400 };
			watch.Tick += delegate {
				if (splash == null) { watch.Stop(); return; }
				var now = DateTime.Now;
				HideMo2();
				bool running = Process.GetProcessesByName("Fallout4").Length > 0;
				string state = "";
				try { if (File.Exists(Splash.StateFile)) using (var r = new StreamReader(new FileStream(Splash.StateFile, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))) state = r.ReadToEnd().Trim(); } catch { }
				if (state != last) { Program.Log("game: " + (state.Length == 0 ? "(no state yet)" : state)); last = state; }
				if (state.Length > 0 && splash.NewCharacter != 3) splash.NewCharacter = 0;  // the game is at its menu: the plugin chooses now
				if (running && gameSeen == DateTime.MinValue) { gameSeen = now; Program.Log("game: Fallout4.exe is running"); }
				if (running) splash.Cover(true);
				Action done = delegate { watch.Stop(); var s = splash; splash = null; s.Finish(delegate { s.Close(); Close(); }); };
				if (gameSeen == DateTime.MinValue) {
					if ((now - started).TotalSeconds > 120) { watch.Stop(); setup.Text = "The game didn't start. Click Connect to Server to try again."; ShowWindow(); }
					return;
				}
				if (!running) {
					watch.Stop();
					Program.Log("game: closed while loading");
					setup.Text = "The game closed while loading. Click Connect to Server to try again.";
					ShowWindow();
					return;
				}
				switch (state) {
				case "menu": splash.SetStep(3, null, null); break;
				case "loading": splash.SetStep(3, "Loading the Commonwealth", null); break;
				case "spawning": splash.SetStep(4, "Arriving in Diamond City", "Getting your new character ready"); break;
				case "world":
					splash.SetStep(4, null, null);
					if (inWorld == DateTime.MinValue) inWorld = now;
					if ((now - inWorld).TotalSeconds > 12) done();  // no server answer yet: the game says so itself
					break;
				case "joined": done(); break;
				case "stuck": done(); break;  // the main menu stayed: the player's to click
				default:
					// A plugin from before 0.4.7 writes nothing: give it time to load, then step aside.
					if ((now - gameSeen).TotalSeconds > 75) done();
					break;
				}
				if ((now - gameSeen).TotalMinutes > 6) done();
			};
			watch.Start();
		}

		// 0.4.8: the window's "Start a new character": the game starts a fresh server character instead of the newest save.
		void NewCharacterClick()
		{
			if (!Ready()) { MessageBox.Show(this, "Finish setup first.", Text); return; }
			if (MessageBox.Show(this, "Start a new character on the server?\r\n\r\nYour current character's saves stay on your PC, but the game starts you fresh in Diamond City with a new starter pack.", Text, MessageBoxButtons.YesNo) != DialogResult.Yes) return;
			if (Splash.AskNewCharacter()) JoinServer();
		}

		void MainClick()
		{
			if (Ready()) JoinServer();
			else StartSetup(true);
			UpdateMain();
		}

		// ---- status ----

		void Refresh2()
		{
			var address = ServerAddress();
			serverLabel.Text = address.Length == 0 ? "No server address: the next update puts it back" : "Server   " + address;
			bool running = Process.GetProcessesByName("steam").Length > 0;
			steam.Text = running ? "\u25CF  Steam running" : "\u25CF  Start Steam first";
			steam.ForeColor = running ? GOOD : BAD;
			var missing = new List<string>();
			if (!File.Exists(Path.Combine(GameDir, "Fallout4.exe"))) missing.Add("Fallout 4 (Game folder)");
			if (!File.Exists(Path.Combine(GameDir, "f4se_loader.exe")) || !File.Exists(Path.Combine(GameDir, F4SE_DLL))) missing.Add("F4SE");
			if (!File.Exists(Path.Combine(AddressDir, ADDRESS_BIN))) missing.Add("Address Library");
			foreach (var extra in EXTRAS) if (!HasExtra(extra)) missing.Add(extra.Folder);
			if (copying) return;  // the copy shows its own progress
			if (missing.Count > 0 && setupRunning) { SetupStep(); return; }
			setup.Text = missing.Count == 0 ? "Ready. Your character loads straight into the world on the server." : "Setup isn't finished (" + string.Join(", ", missing.ToArray()) + "). Click Finish setup.";
			setup.ForeColor = missing.Count == 0 ? MUTED : BAD;
			setupButton.Text = "Finish setup";
			if (missing.Count == 0 && setupRunning) {
				setupRunning = false;
				if (autoConnect) AutoConnect();
				else MessageBox.Show(this, "Setup is done: Fallout 4 Online is ready.\r\n\r\nStart Steam, then click CONNECT TO SERVER.", Text);
			}
		}

		// ---- settings ----

		static Dictionary<string, string> ReadKeys(string a_file)
		{
			var values = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
			if (!File.Exists(a_file)) return values;
			foreach (var line in File.ReadAllLines(a_file)) {
				int at = line.IndexOf('=');
				if (at > 0) values[line.Substring(0, at).Trim()] = line.Substring(at + 1).Trim();
			}
			return values;
		}

		static string Clean(string a_text)
		{
			var sb = new StringBuilder();
			foreach (char c in a_text.Trim()) if (c >= ' ' && c != '=' && c != '\r' && c != '\n') sb.Append(c);
			return sb.ToString();
		}

		// ---- the dedicated server ----

		string ServerFile { get { return Path.Combine(root, "server.txt"); } }

		// The address in server.txt: its first line that isn't empty or a # comment, "host" or "host:port" (port 7779 if none).
		string ServerAddress()
		{
			try {
				if (!File.Exists(ServerFile)) return "";
				foreach (var line in File.ReadAllLines(ServerFile)) {
					var t = Clean(line);
					if (t.Length > 0 && !t.StartsWith("#")) return t;
				}
			} catch { }
			return "";
		}

		// 0.4.7: one server, the group's own (mic's wish: everyone plays there, no hosting, no other servers). Its address
		// comes with the install and with every update (server.txt); there is nothing to pick.
		void JoinServer()
		{
			if (ServerAddress().Length == 0) { MessageBox.Show(this, NO_SERVER, Text); return; }
			Launch();
		}

		const string NO_SERVER = "This copy of Fallout 4 Online has no server address (server.txt is missing). The next update puts it back.";

		bool Launch()
		{
			try {
				if (!File.Exists(Path.Combine(GameDir, "f4se_loader.exe"))) { MessageBox.Show(this, setup.Text, Text); return false; }
				FixMo2();
				FixGameIni();
				WriteModIni();
				var start = new ProcessStartInfo(Path.Combine(Mo2, "ModOrganizer.exe"), "\"moshortcut://:F4SE\"") { WorkingDirectory = Mo2, WindowStyle = ProcessWindowStyle.Minimized, UseShellExecute = true };
				Program.Log("starting the game through MO2, server " + ServerAddress());
				Process.Start(start);
				WindowState = FormWindowState.Minimized;
				return true;
			} catch (Exception e) {
				Program.Log("could not start the game: " + e);
				MessageBox.Show(this, "Could not start the game: " + e.Message, Text);
				return false;
			}
		}

		// Points MO2 at this folder (the folder can be moved or given to a friend) and keeps the profile to the online mods.
		void FixMo2()
		{
			var iniPath = Path.Combine(Mo2, "ModOrganizer.ini");
			var ini = File.ReadAllText(iniPath);
			string gameBack = GameDir.Replace(@"\", @"\\"), gameFwd = GameDir.Replace('\\', '/');
			ini = Regex.Replace(ini, @"(?m)^gamePath=.*$", "gamePath=@ByteArray(" + gameBack.Replace("$", "$$") + ")");
			ini = Regex.Replace(ini, @"(?m)^selected_profile=.*$", "selected_profile=@ByteArray(" + PROFILE + ")");
			ini = Regex.Replace(ini, @"(?m)^(\d+)\\binary=.*f4se_loader\.exe\s*$", "$1\\binary=" + gameFwd.Replace("$", "$$") + "/f4se_loader.exe");
			ini = Regex.Replace(ini, @"(?m)^(\d+)\\workingDirectory=.*$", "$1\\workingDirectory=" + gameFwd.Replace("$", "$$"));
			// 0.4.7: no "Mod Organizer is locked" box while the game runs (it only starts the game here)
			if (Regex.IsMatch(ini, @"(?m)^lock_gui=")) ini = Regex.Replace(ini, @"(?m)^lock_gui=.*$", "lock_gui=false");
			else if (Regex.IsMatch(ini, @"(?m)^\[Settings\][ \t]*\r?$")) ini = Regex.Replace(ini, @"(?m)^\[Settings\][ \t]*\r?$", "[Settings]\r\nlock_gui=false");
			else ini += "\r\n[Settings]\r\nlock_gui=false\r\n";
			File.WriteAllText(iniPath, ini);
			var profile = Path.Combine(Mo2, @"profiles\" + PROFILE);
			Directory.CreateDirectory(profile);
			var list = new StringBuilder("# This file was automatically generated by Mod Organizer.\r\n");
			foreach (var extra in EXTRAS) if (Directory.Exists(Path.Combine(Mo2, @"mods\" + extra.Folder))) list.Append("+" + extra.Folder + "\r\n");
			foreach (var mod in MODS) if (mod != "Addictol" || Directory.Exists(Path.Combine(Mo2, @"mods\Addictol"))) list.Append("+" + mod + "\r\n");
			File.WriteAllText(Path.Combine(profile, "modlist.txt"), list.ToString());
			// The extras' plugins, switched on in a fixed order (the same in every game, which the session doesn't need but
			// keeps form ids alike); the game, DLC and Creation Club masters load on their own.
			var plugins = new StringBuilder("# This file was automatically generated by Mod Organizer.\r\n");
			foreach (var plugin in PLUGIN_ORDER) {
				foreach (var extra in EXTRAS) {
					if (Array.IndexOf(extra.Plugins, plugin) >= 0 && File.Exists(Path.Combine(Mo2, @"mods\" + extra.Folder + "\\" + plugin))) plugins.Append("*" + plugin + "\r\n");
				}
			}
			File.WriteAllText(Path.Combine(profile, "plugins.txt"), plugins.ToString());
			var appId = Path.Combine(GameDir, "steam_appid.txt");
			if (!File.Exists(appId)) File.WriteAllText(appId, "377160");
		}

		// No Bethesda intro video and no wait on the main menu: this copy's own profile ini only (MO2 local settings). The
		// normal Fallout 4's ini in Documents is never touched.
		void FixGameIni()
		{
			var file = Path.Combine(Mo2, @"profiles\" + PROFILE + @"\fallout4custom.ini");
			SetIniKey(file, "General", "sIntroSequence", "");
			SetIniKey(file, "General", "uMainMenuDelayBeforeAllowSkip", "0");
			// 0.4.7: the loading screen stays on top of the game while it loads, which exclusive full screen doesn't allow
			// (the game would drop out of it): full screen becomes borderless full screen, the same picture.
			var prefs = Path.Combine(Mo2, @"profiles\" + PROFILE + @"\fallout4prefs.ini");
			try {
				if (File.Exists(prefs) && Regex.IsMatch(File.ReadAllText(prefs), @"(?mi)^\s*bFull Screen\s*=\s*1\s*$")) {
					var screen = Screen.PrimaryScreen.Bounds;
					SetIniKey(prefs, "Display", "bFull Screen", "0");
					SetIniKey(prefs, "Display", "bBorderless", "1");
					SetIniKey(prefs, "Display", "iSize W", screen.Width.ToString());
					SetIniKey(prefs, "Display", "iSize H", screen.Height.ToString());
					Program.Log("game display: exclusive full screen -> borderless " + screen.Width + "x" + screen.Height);
				}
			} catch (Exception e) { Program.Log("game display: " + e.Message); }
		}

		static void SetIniKey(string a_file, string a_section, string a_key, string a_value)
		{
			var lines = File.Exists(a_file) ? new List<string>(File.ReadAllLines(a_file)) : new List<string>();
			int section = -1, end = lines.Count;
			for (int i = 0; i < lines.Count; i++) {
				var t = lines[i].Trim();
				if (t.StartsWith("[")) {
					if (section >= 0) { end = i; break; }
					if (t.Equals("[" + a_section + "]", StringComparison.OrdinalIgnoreCase)) section = i;
				}
			}
			if (section < 0) { lines.Add("[" + a_section + "]"); section = lines.Count - 1; end = lines.Count; }
			for (int i = section + 1; i < end; i++) {
				if (Regex.IsMatch(lines[i], "^\\s*" + a_key + "\\s*=", RegexOptions.IgnoreCase)) { lines[i] = a_key + "=" + a_value; File.WriteAllLines(a_file, lines.ToArray()); return; }
			}
			lines.Insert(end, a_key + "=" + a_value);
			File.WriteAllLines(a_file, lines.ToArray());
		}

		// Copies a save the player picks (normally from their normal Fallout 4) into this copy's own saves, so that character
		// can play online. Only read: the original save is never changed or moved.
		void ImportCharacter()
		{
			using (var pick = new OpenFileDialog { Title = "Pick a Fallout 4 save to copy", Filter = "Fallout 4 saves (*.fos)|*.fos",
				InitialDirectory = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), @"My Games\Fallout4\Saves") }) {
				if (pick.ShowDialog(this) != DialogResult.OK) return;
				try {
					var saves = Path.Combine(Mo2, @"profiles\" + PROFILE + @"\saves");
					Directory.CreateDirectory(saves);
					var name = Path.GetFileNameWithoutExtension(pick.FileName) + " (imported)";
					var target = Path.Combine(saves, name + ".fos");
					if (Path.GetFullPath(pick.FileName).Equals(Path.GetFullPath(target), StringComparison.OrdinalIgnoreCase)) return;
					File.Copy(pick.FileName, target, true);
					File.SetLastWriteTime(target, DateTime.Now);  // the newest save: it loads on the next PLAY ON SERVER, HOST or BROWSE GAMES
					var cosave = Path.ChangeExtension(pick.FileName, ".f4se");
					if (File.Exists(cosave)) File.Copy(cosave, Path.Combine(saves, name + ".f4se"), true);
					MessageBox.Show(this, "Copied. Your original save was not changed.\r\nIt loads the next time you start the game from this launcher.\r\n\r\n" +
						"If that character used other mods, the game may warn about missing content: items from those mods will be gone in this copy.", Text);
				} catch (Exception e) {
					MessageBox.Show(this, "Could not copy the save: " + e.Message, Text);
				}
			}
		}

		void WriteModIni()
		{
			var values = new Dictionary<string, string>();
			// 0.3.1 wrote the name typed in the launcher: from 0.3.2 the Steam name (empty), once; a name set in game stays.
			if (File.Exists(Settings)) {
				values["sPlayerName"] = "";
				try { File.Delete(Settings); } catch { }
			}
			values["bAutoStart"] = "true";
			values["bOnlineOnly"] = "true";
			values["bHost"] = "false";
			values["sJoinCode"] = "";
			// The game connects to the server over direct UDP as soon as it starts (Session.cpp), whatever sTransport says.
			values["sServerAddress"] = ServerAddress();
			values["sPassword"] = "";
			values["bOpenBrowser"] = "false";
			Directory.CreateDirectory(Path.GetDirectoryName(ModIni));
			var old = File.Exists(ModIni) ? File.ReadAllText(ModIni) : "";
			// 0.4.0's new defaults, over the old ones the game wrote at its first start (a value the player changed stays).
			if (Regex.IsMatch(old, @"(?m)^\s*iBleedOutSeconds\s*=\s*45\s*$")) values["iBleedOutSeconds"] = "30";
			if (Regex.IsMatch(old, @"(?m)^\s*iGroupDifficulty\s*=\s*0\s*$")) values["iGroupDifficulty"] = "25";
			var lines = File.Exists(ModIni) ? new List<string>(File.ReadAllLines(ModIni)) : new List<string> { "# F4Multiplayer settings (the game adds the rest on its first start)" };
			foreach (var pair in values) {
				bool found = false;
				for (int i = 0; i < lines.Count; i++) {
					if (Regex.IsMatch(lines[i], "^\\s*" + pair.Key + "\\s*=", RegexOptions.IgnoreCase)) { lines[i] = pair.Key + " = " + pair.Value; found = true; }
				}
				if (!found) lines.Add(pair.Key + " = " + pair.Value);
			}
			File.WriteAllLines(ModIni, lines.ToArray());
		}

		// ---- a friend's first setup (the installer starts it with --setup; "Finish setup" starts it again) ----
		// 1. Their own Steam Fallout 4 is copied into Game (found through Steam, nothing to pick). Bethesda's files are never
		//    shipped with Fallout 4 Online: every player copies the game they own.
		// 2. F4SE and the Address Library: their authors only allow Nexus Mods to hand them out, so the launcher opens their
		//    pages and picks the downloads up from the Downloads folder by itself (or from a file the player picks).

		const string PICK_TEXT = "I downloaded it somewhere else...";
		const string F4SE_DLL = "f4se_1_11_240.dll";
		const string ADDRESS_BIN = "version-1-11-240-0.bin";
		const string GAME_VERSION = "1.11.240";
		const string F4SE_PAGE = "https://www.nexusmods.com/fallout4/mods/42147?tab=files";
		const string ADDRESS_PAGE = "https://www.nexusmods.com/fallout4/mods/47327?tab=files";

		bool setupRunning, copying, openedF4se, openedAddress;
		readonly Dictionary<string, DateTime> looked = new Dictionary<string, DateTime>(StringComparer.OrdinalIgnoreCase);
		string AddressDir { get { return Path.Combine(Mo2, @"mods\Address Library for F4SE Plugins\F4SE\Plugins"); } }
		string SevenZip { get { return Path.Combine(root, @"tools\7za.exe"); } }

		void StartSetup(bool a_clicked)
		{
			if (copying) return;
			setupRunning = true;
			openedF4se = openedAddress = false;
			SetupStep();
		}

		void SetupStep()
		{
			if (copying) return;
			if (!File.Exists(Path.Combine(GameDir, "Fallout4.exe"))) { CopyGame(); return; }
			bool f4se = File.Exists(Path.Combine(GameDir, "f4se_loader.exe")) && File.Exists(Path.Combine(GameDir, F4SE_DLL));
			bool address = File.Exists(Path.Combine(AddressDir, ADDRESS_BIN));
			if (!f4se || !address) LookInDownloads(!f4se, !address);
			f4se = File.Exists(Path.Combine(GameDir, "f4se_loader.exe")) && File.Exists(Path.Combine(GameDir, F4SE_DLL));
			address = File.Exists(Path.Combine(AddressDir, ADDRESS_BIN));
			if (!f4se) {
				setup.Text = "Step 2 of " + StepCount + ": download F4SE (for game version " + GAME_VERSION + ") from the page that opened: Files, Manual download. Waiting for it in Downloads...";
				setup.ForeColor = GOLD;
				if (!openedF4se) { openedF4se = true; Open(F4SE_PAGE); }
				setupButton.Text = PICK_TEXT;
				setupButton.Visible = true;
				return;
			}
			if (!address) {
				setup.Text = "Step 3 of " + StepCount + ": download Address Library (the file for " + GAME_VERSION + " or \"All in one\") from the page that opened. Waiting for it in Downloads...";
				setup.ForeColor = GOLD;
				if (!openedAddress) { openedAddress = true; Open(ADDRESS_PAGE); }
				setupButton.Text = PICK_TEXT;
				setupButton.Visible = true;
				return;
			}
			if (unpacking != null) {
				setup.Text = "Installing " + unpacking + " from your Downloads (a big one can take a few minutes)...";
				setup.ForeColor = GOLD;
				setupButton.Visible = false;
				return;
			}
			if (LookForExtras()) { SetupStep(); return; }
			var next = MissingExtra();
			if (next != null) {
				int step = 4 + Array.IndexOf(EXTRAS, next);
				setup.Text = "Step " + step + " of " + StepCount + ": download " + next.Folder + " (" + next.Hint + ") from the page that opened: Manual download, then Slow download. Waiting for it in Downloads...";
				setup.ForeColor = GOLD;
				if (!openedExtra.Contains(next.Id)) { openedExtra.Add(next.Id); Open(next.Page); }
				setupButton.Text = PICK_TEXT;
				setupButton.Visible = true;
				return;
			}
			setupButton.Text = "Finish setup";
			Refresh2();
		}

		static int StepCount { get { return 3 + EXTRAS.Length; } }
		readonly HashSet<string> openedExtra = new HashSet<string>();
		volatile string unpacking;  // the extra being unpacked on a worker thread (a 2 GB archive takes minutes)

		bool HasExtra(Extra a_extra)
		{
			var dir = Path.Combine(Mo2, @"mods\" + a_extra.Folder);
			if (!Directory.Exists(dir)) return false;
			foreach (var plugin in a_extra.Plugins) if (!File.Exists(Path.Combine(dir, plugin))) return false;
			return Directory.GetFiles(dir, a_extra.Marker, SearchOption.AllDirectories).Length > 0;
		}

		Extra MissingExtra()
		{
			foreach (var extra in EXTRAS) if (!HasExtra(extra)) return extra;
			return null;
		}

		// New archives in Downloads whose names look like a missing extra's (Nexus names a download after the mod and its id).
		// Unpacks the first one it finds on a worker thread and says so (true); false: nothing new to take.
		bool LookForExtras()
		{
			var folder = DownloadsFolder();
			if (!Directory.Exists(folder) || !File.Exists(SevenZip)) return false;
			foreach (var file in Directory.GetFiles(folder)) {
				var ext = Path.GetExtension(file).ToLowerInvariant();
				if (ext != ".7z" && ext != ".zip") continue;
				var name = Path.GetFileName(file).ToLowerInvariant();
				foreach (var extra in EXTRAS) {
					if (HasExtra(extra)) continue;
					bool match = false;
					foreach (var key in extra.Keys) if (name.Contains(key)) match = true;
					if (!match) continue;
					DateTime seen, written = File.GetLastWriteTimeUtc(file);
					if (looked.TryGetValue(file, out seen) && seen == written) continue;
					// Chrome and Edge write to a .crdownload/.partial first: an archive with its final name is complete.
					looked[file] = written;
					var archive = file; var which = extra;
					unpacking = extra.Folder;
					Program.Log("installing " + extra.Folder + " from " + Path.GetFileName(file));
					var worker = new Thread(() => {
						try { Program.Log(which.Folder + (TakeExtra(archive, which) ? ": installed" : ": not installed (see above)")); }
						catch (Exception e) { Program.Log(which.Folder + ": " + e); }
						finally { unpacking = null; }
					}) { IsBackground = true };
					worker.Start();
					return true;
				}
			}
			return false;
		}

		// Unpacks the archive and copies into MO2\mods\<extra> each folder that holds one of its plugins (or, for an F4SE
		// plugin, the folder above its F4SE folder): that keeps a mod's .ba2 files beside its .esp and leaves out a FOMOD's
		// optional patches.
		bool TakeExtra(string a_archive, Extra a_extra)
		{
			var temp = Path.Combine(Path.GetTempPath(), "Fallout4Online-setup-" + Guid.NewGuid().ToString("N"));
			try {
				Directory.CreateDirectory(temp);
				var start = new ProcessStartInfo(SevenZip, "x -y -o\"" + temp + "\" \"" + a_archive + "\"") {
					CreateNoWindow = true, UseShellExecute = false, WindowStyle = ProcessWindowStyle.Hidden };
				using (var p = Process.Start(start)) { if (!p.WaitForExit(600000)) { try { p.Kill(); } catch { } } }
				var roots = new List<string>();
				var wanted = new List<string>(a_extra.Plugins);
				if (wanted.Count == 0) wanted.Add(a_extra.Marker);
				foreach (var want in wanted) {
					var found = Directory.GetFiles(temp, want, SearchOption.AllDirectories);
					if (found.Length == 0) { Program.Log(a_extra.Folder + ": " + want + " isn't in " + Path.GetFileName(a_archive)); return false; }
					var dir = Path.GetDirectoryName(found[0]);
					// An F4SE plugin sits in <root>\F4SE\Plugins: the mod's root is two folders up.
					var plugins = new DirectoryInfo(dir);
					if (plugins.Name.Equals("Plugins", StringComparison.OrdinalIgnoreCase) && plugins.Parent != null && plugins.Parent.Name.Equals("F4SE", StringComparison.OrdinalIgnoreCase))
						dir = plugins.Parent.Parent.FullName;
					if (!roots.Contains(dir)) roots.Add(dir);
				}
				// Copied beside the mod's folder first and renamed when complete, so a copy cut short never looks installed.
				var target = Path.Combine(Mo2, @"mods\" + a_extra.Folder);
				var partial = target + ".installing";
				if (Directory.Exists(partial)) Directory.Delete(partial, true);
				foreach (var dir in roots) CopyTree(dir, partial);
				if (Directory.Exists(target)) Directory.Delete(target, true);
				Directory.Move(partial, target);
				return HasExtra(a_extra);
			} catch (Exception e) {
				Program.Log(a_extra.Folder + ": " + e);
				return false;
			} finally {
				try { Directory.Delete(temp, true); } catch { }
			}
		}

		// Moves (or copies, across drives) a folder's files into another; the source is a temporary unpack.
		static void CopyTree(string a_from, string a_to)
		{
			Directory.CreateDirectory(a_to);
			foreach (var file in Directory.GetFiles(a_from)) {
				var name = Path.GetFileName(file);
				if (name.Equals("fomod", StringComparison.OrdinalIgnoreCase)) continue;
				var to = Path.Combine(a_to, name);
				if (File.Exists(to)) File.Delete(to);
				try { File.Move(file, to); } catch (IOException) { File.Copy(file, to, true); }  // a move is instant on the same drive
			}
			foreach (var dir in Directory.GetDirectories(a_from)) {
				var name = Path.GetFileName(dir);
				if (name.Equals("fomod", StringComparison.OrdinalIgnoreCase)) continue;
				CopyTree(dir, Path.Combine(a_to, name));
			}
		}

		// Web pages open in Google Chrome when it is installed (whatever the Windows default is), otherwise in the default.
		static void Open(string a_url)
		{
			if (a_url.StartsWith("http", StringComparison.OrdinalIgnoreCase)) {
				var chrome = ChromePath();
				if (chrome != null) { try { Process.Start(chrome, "\"" + a_url + "\""); return; } catch { } }
			}
			try { Process.Start(a_url); } catch { }
		}

		static string ChromePath()
		{
			foreach (var hive in new[] { Registry.CurrentUser, Registry.LocalMachine }) {
				try {
					using (var k = hive.OpenSubKey(@"Software\Microsoft\Windows\CurrentVersion\App Paths\chrome.exe")) {
						var v = k == null ? null : k.GetValue("") as string;
						if (!string.IsNullOrEmpty(v) && File.Exists(v.Trim('"'))) return v.Trim('"');
					}
				} catch { }
			}
			foreach (var env in new[] { "ProgramFiles", "ProgramFiles(x86)", "LocalAppData" }) {
				var dir = Environment.GetEnvironmentVariable(env);
				if (string.IsNullOrEmpty(dir)) continue;
				var exe = Path.Combine(dir, @"Google\Chrome\Application\chrome.exe");
				if (File.Exists(exe)) return exe;
			}
			return null;
		}

		static string DownloadsFolder()
		{
			try {
				using (var k = Registry.CurrentUser.OpenSubKey(@"Software\Microsoft\Windows\CurrentVersion\Explorer\User Shell Folders")) {
					var v = k == null ? null : k.GetValue("{374DE290-123F-4565-9164-39C4925E467B}") as string;
					if (!string.IsNullOrEmpty(v)) { v = Environment.ExpandEnvironmentVariables(v); if (Directory.Exists(v)) return v; }
				}
			} catch { }
			return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "Downloads");
		}

		// Looks at new archives in Downloads whose names look like F4SE's or the Address Library's and takes the files out.
		void LookInDownloads(bool a_f4se, bool a_address)
		{
			var folder = DownloadsFolder();
			if (!Directory.Exists(folder) || !File.Exists(SevenZip)) return;
			foreach (var file in Directory.GetFiles(folder)) {
				var ext = Path.GetExtension(file).ToLowerInvariant();
				if (ext != ".7z" && ext != ".zip") continue;
				var name = Path.GetFileName(file).ToLowerInvariant();
				bool maybeF4se = name.Contains("f4se") || name.Contains("script extender") || name.Contains("42147");
				bool maybeAddress = name.Contains("address") || name.Contains("47327");
				if (!(a_f4se && maybeF4se) && !(a_address && maybeAddress)) continue;
				DateTime seen, written = File.GetLastWriteTimeUtc(file);
				if (looked.TryGetValue(file, out seen) && seen == written) continue;
				looked[file] = written;
				TakeFrom(file, a_f4se, a_address);
			}
		}

		// Takes F4SE's two files and/or the Address Library's bin out of an archive, whatever folders they are in.
		bool TakeFrom(string a_archive, bool a_f4se, bool a_address)
		{
			var temp = Path.Combine(Path.GetTempPath(), "Fallout4Online-setup-" + Guid.NewGuid().ToString("N"));
			try {
				Directory.CreateDirectory(temp);
				var start = new ProcessStartInfo(SevenZip, "e -y -r -o\"" + temp + "\" \"" + a_archive + "\" f4se_loader.exe " + F4SE_DLL + " " + ADDRESS_BIN) {
					CreateNoWindow = true, UseShellExecute = false, WindowStyle = ProcessWindowStyle.Hidden };
				using (var p = Process.Start(start)) { if (!p.WaitForExit(120000)) { try { p.Kill(); } catch { } } }
				bool took = false;
				if (a_f4se && File.Exists(Path.Combine(temp, "f4se_loader.exe")) && File.Exists(Path.Combine(temp, F4SE_DLL))) {
					File.Copy(Path.Combine(temp, "f4se_loader.exe"), Path.Combine(GameDir, "f4se_loader.exe"), true);
					File.Copy(Path.Combine(temp, F4SE_DLL), Path.Combine(GameDir, F4SE_DLL), true);
					took = true;
				}
				if (a_address && File.Exists(Path.Combine(temp, ADDRESS_BIN))) {
					Directory.CreateDirectory(AddressDir);
					File.Copy(Path.Combine(temp, ADDRESS_BIN), Path.Combine(AddressDir, ADDRESS_BIN), true);
					took = true;
				}
				return took;
			} catch {
				return false;
			} finally {
				try { Directory.Delete(temp, true); } catch { }
			}
		}

		// PICK_TEXT: the player picks the archive.
		void PickDownload()
		{
			using (var pick = new OpenFileDialog { Title = "Pick the download (.7z or .zip)", Filter = "Archives (*.7z;*.zip)|*.7z;*.zip" }) {
				if (pick.ShowDialog(this) != DialogResult.OK) return;
				if (unpacking != null) return;
				bool took = TakeFrom(pick.FileName, true, true);
				var extra = MissingExtra();
				if (!took && extra != null) took = TakeExtra(pick.FileName, extra);
				if (!took)
					MessageBox.Show(this, "That file has neither F4SE for " + GAME_VERSION + " (" + F4SE_DLL + ") nor the Address Library's " + ADDRESS_BIN + ".", Text);
				SetupStep();
			}
		}

		// The Fallout 4 folders Steam knows of: Bethesda's registry key, then every Steam library.
		static List<string> SteamFallout4Folders()
		{
			var found = new List<string>();
			Action<string> add = delegate (string a_dir) {
				if (string.IsNullOrEmpty(a_dir)) return;
				a_dir = a_dir.Replace('/', '\\').TrimEnd('\\');
				if (File.Exists(Path.Combine(a_dir, "Fallout4.exe")) && !found.Exists(d => d.Equals(a_dir, StringComparison.OrdinalIgnoreCase))) found.Add(a_dir);
			};
			foreach (var key in new[] { @"SOFTWARE\WOW6432Node\Bethesda Softworks\Fallout4", @"SOFTWARE\Bethesda Softworks\Fallout4" }) {
				try { using (var k = Registry.LocalMachine.OpenSubKey(key)) { if (k != null) add(k.GetValue("installed path") as string); } } catch { }
			}
			var steamRoots = new List<string>();
			try { using (var k = Registry.CurrentUser.OpenSubKey(@"Software\Valve\Steam")) { if (k != null) steamRoots.Add(k.GetValue("SteamPath") as string); } } catch { }
			try { using (var k = Registry.LocalMachine.OpenSubKey(@"SOFTWARE\WOW6432Node\Valve\Steam")) { if (k != null) steamRoots.Add(k.GetValue("InstallPath") as string); } } catch { }
			foreach (var steamRoot in steamRoots) {
				if (string.IsNullOrEmpty(steamRoot)) continue;
				var libraries = new List<string> { steamRoot };
				try {
					var vdf = Path.Combine(steamRoot.Replace('/', '\\'), @"steamapps\libraryfolders.vdf");
					if (File.Exists(vdf))
						foreach (Match m in Regex.Matches(File.ReadAllText(vdf), "\"path\"\\s+\"([^\"]+)\""))
							libraries.Add(m.Groups[1].Value.Replace(@"\\", @"\"));
				} catch { }
				foreach (var library in libraries) add(Path.Combine(library.Replace('/', '\\'), @"steamapps\common\Fallout 4"));
			}
			return found;
		}

		static string GameVersion(string a_dir)
		{
			try {
				var info = FileVersionInfo.GetVersionInfo(Path.Combine(a_dir, "Fallout4.exe"));
				return info.FileMajorPart + "." + info.FileMinorPart + "." + info.FileBuildPart;
			} catch { return "?"; }
		}

		static long FolderSize(string a_dir)
		{
			long size = 0;
			foreach (var file in Directory.GetFiles(a_dir, "*", SearchOption.AllDirectories)) size += new FileInfo(file).Length;
			return size;
		}

		void CopyGame()
		{
			var folders = SteamFallout4Folders();
			string source = folders.Count > 0 ? folders[0] : null;
			foreach (var dir in folders) if (GameVersion(dir) == GAME_VERSION) { source = dir; break; }
			if (source == null) {
				setupRunning = false;
				if (MessageBox.Show(this, "Fallout 4 was not found in your Steam library.\r\n\r\nFallout 4 Online needs your own copy of Fallout 4 on Steam, installed and updated. " +
					"Install it in Steam, then click Finish setup.\r\n\r\nIs it installed somewhere Steam doesn't say? Click Yes to pick its folder.", Text, MessageBoxButtons.YesNo) != DialogResult.Yes) {
					Open("steam://store/377160");
					Refresh2();
					return;
				}
				using (var pick = new FolderBrowserDialog { Description = "Pick your Steam Fallout 4 folder (the one with Fallout4.exe)" }) {
					if (pick.ShowDialog(this) != DialogResult.OK) return;
					source = pick.SelectedPath;
				}
				if (!File.Exists(Path.Combine(source, "Fallout4.exe"))) { MessageBox.Show(this, "That folder has no Fallout4.exe.", Text); return; }
				setupRunning = true;
			}
			if (Path.GetFullPath(source).TrimEnd('\\').Equals(GameDir, StringComparison.OrdinalIgnoreCase)) return;
			var version = GameVersion(source);
			if (version != GAME_VERSION) {
				MessageBox.Show(this, "Your Fallout 4 is version " + version + ", and Fallout 4 Online needs " + GAME_VERSION + ".\r\n\r\n" +
					"Let Steam update Fallout 4 (Library, Fallout 4, Update), then click Finish setup.", Text);
				setupRunning = false;
				Refresh2();
				return;
			}
			copying = true;
			setupButton.Enabled = false;
			setup.ForeColor = GOLD;
			setup.Text = "Step 1 of " + StepCount + ": copying your Steam Fallout 4 (your Steam copy is not changed)...";
			var worker = new Thread(() => {
				string error = null;
				try {
					long need = FolderSize(source), done = 0;
					var drive = new DriveInfo(Path.GetPathRoot(GameDir));
					if (drive.AvailableFreeSpace < need + (1L << 30))
						throw new IOException("not enough free space on " + drive.Name + ": it needs about " + (need >> 30) + " GB free");
					foreach (var file in Directory.GetFiles(source, "*", SearchOption.AllDirectories)) {
						var target = Path.Combine(GameDir, file.Substring(source.TrimEnd('\\').Length + 1));
						Directory.CreateDirectory(Path.GetDirectoryName(target));
						long length = new FileInfo(file).Length;
						if (!File.Exists(target) || new FileInfo(target).Length != length) File.Copy(file, target, true);
						done += length;
						long d = done;
						BeginInvoke((Action)(() => setup.Text = "Step 1 of " + StepCount + ": copying your Steam Fallout 4... " + (d >> 30) + " of " + (need >> 30) + " GB (your Steam copy is not changed)"));
					}
					File.WriteAllText(Path.Combine(GameDir, "steam_appid.txt"), "377160");
				} catch (Exception e) {
					error = e.Message;
				}
				BeginInvoke((Action)(() => {
					copying = false;
					setupButton.Enabled = true;
					if (error != null) { setupRunning = false; MessageBox.Show(this, "The copy stopped: " + error + "\r\nClick Finish setup to carry on.", Text); }
					Refresh2();
				}));
			});
			worker.IsBackground = true;
			worker.Start();
		}
	}

	// The launcher's big action button: rounded, amber gradient, hover and pressed states.
	class AccentButton : Control
	{
		bool hover, down;

		public AccentButton()
		{
			SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.UserPaint | ControlStyles.ResizeRedraw | ControlStyles.SupportsTransparentBackColor, true);
			BackColor = Color.Transparent;
			Cursor = Cursors.Hand;
		}

		protected override void OnMouseEnter(EventArgs e) { hover = true; Invalidate(); base.OnMouseEnter(e); }
		protected override void OnMouseLeave(EventArgs e) { hover = down = false; Invalidate(); base.OnMouseLeave(e); }
		protected override void OnMouseDown(MouseEventArgs e) { down = true; Invalidate(); base.OnMouseDown(e); }
		protected override void OnMouseUp(MouseEventArgs e) { down = false; Invalidate(); base.OnMouseUp(e); }
		protected override void OnEnabledChanged(EventArgs e) { Cursor = Enabled ? Cursors.Hand : Cursors.Default; Invalidate(); base.OnEnabledChanged(e); }
		protected override void OnTextChanged(EventArgs e) { Invalidate(); base.OnTextChanged(e); }

		protected override void OnPaint(PaintEventArgs e)
		{
			var g = e.Graphics;
			g.SmoothingMode = System.Drawing.Drawing2D.SmoothingMode.AntiAlias;
			var rect = new Rectangle(0, down ? 2 : 0, Width - 1, Height - 3);
			Color top, bottom, text;
			if (!Enabled) { top = Color.FromArgb(44, 50, 62); bottom = Color.FromArgb(36, 41, 52); text = Color.FromArgb(150, 158, 172); }
			else if (hover) { top = Color.FromArgb(255, 214, 92); bottom = Color.FromArgb(240, 168, 30); text = Color.FromArgb(20, 22, 28); }
			else { top = Color.FromArgb(252, 200, 64); bottom = Color.FromArgb(226, 150, 20); text = Color.FromArgb(20, 22, 28); }
			if (Enabled && !down)
				using (var shadow = MainForm.Rounded(new Rectangle(2, 6, Width - 5, Height - 7), 12))
				using (var brush = new SolidBrush(Color.FromArgb(70, 0, 0, 0))) g.FillPath(brush, shadow);
			using (var path = MainForm.Rounded(rect, 12))
			using (var brush = new System.Drawing.Drawing2D.LinearGradientBrush(rect, top, bottom, 90f)) {
				g.FillPath(brush, path);
				using (var hi = new Pen(Color.FromArgb(Enabled ? 90 : 25, 255, 255, 255))) g.DrawArc(hi, rect.X + 1, rect.Y + 1, 22, 22, 180, 90);
			}
			TextRenderer.DrawText(g, Text, Font, rect, text, TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.SingleLine);
		}
	}
}
