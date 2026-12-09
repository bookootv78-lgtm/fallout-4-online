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
[assembly: System.Reflection.AssemblyVersion("0.4.3.0")]

namespace Fallout4Online
{
	static class Program
	{
		[STAThread]
		static void Main(string[] a_args)
		{
			Application.EnableVisualStyles();
			Application.SetCompatibleTextRenderingDefault(false);
			bool setup = false;
			foreach (var arg in a_args) if (arg.Equals("--setup", StringComparison.OrdinalIgnoreCase)) setup = true;
			Application.Run(new MainForm(setup));
		}
	}

	class MainForm : Form
	{
		readonly string root = AppDomain.CurrentDomain.BaseDirectory.TrimEnd('\\');
		string Mo2 { get { return Path.Combine(root, "MO2"); } }
		string GameDir { get { return Path.Combine(root, "Game"); } }
		string ModIni { get { return Path.Combine(Mo2, @"overwrite\F4SE\Plugins\F4Multiplayer.ini"); } }
				string Settings { get { return Path.Combine(root, "launcher-settings.ini"); } }
		const string PROFILE = "Fallout 4 Online";
		static readonly string[] MODS = { "Fallout 4 Online", "Address Library for F4SE Plugins" };  // top wins in MO2

		readonly Label steam = new Label();
		readonly Label setup = new Label();
		readonly Label serverLabel = new Label();
		readonly Button setupButton = new Button();
		readonly System.Windows.Forms.Timer timer = new System.Windows.Forms.Timer();

		static readonly Color BACK = Color.FromArgb(18, 28, 42), PANEL = Color.FromArgb(28, 42, 62), GOLD = Color.FromArgb(240, 200, 40);

		public MainForm(bool a_autoSetup)
		{
			Text = "Fallout 4 Online";
			try { Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath); } catch { }
			FormBorderStyle = FormBorderStyle.FixedSingle;
			MaximizeBox = false;
			StartPosition = FormStartPosition.CenterScreen;
			ClientSize = new Size(560, 470);
			BackColor = BACK;
			ForeColor = Color.White;
			Font = new Font("Segoe UI", 10f);

			var title = new Label { Text = "FALLOUT 4 ONLINE", Font = new Font("Segoe UI", 22f, FontStyle.Bold), ForeColor = GOLD, AutoSize = false, TextAlign = ContentAlignment.MiddleCenter, Bounds = new Rectangle(0, 10, 560, 46) };
			Controls.Add(title);
			steam.Bounds = new Rectangle(20, 58, 520, 22);
			steam.TextAlign = ContentAlignment.MiddleCenter;
			Controls.Add(steam);

			// Only two buttons. The player name is the Steam name (change it in game: F1, Settings); the game starts or
			// carries on by itself (no main menu, no intro), straight into the world.
			// 0.4.3: a third button joins the community's dedicated server (F4MPServer) by its address, kept in server.txt
			// beside this launcher, so nobody's own game has to host.
			var serverButton = Big("PLAY ON SERVER", new Rectangle(20, 96, 520, 78));
			serverButton.Font = new Font("Segoe UI", 18f, FontStyle.Bold);
			serverButton.Click += delegate { JoinServer(); };
			Controls.Add(serverButton);
			serverLabel.Bounds = new Rectangle(20, 176, 400, 20);
			serverLabel.ForeColor = Color.Silver;
			serverLabel.Font = new Font("Segoe UI", 8.5f);
			Controls.Add(serverLabel);
			var change = new LinkLabel { Text = "Change server...", Bounds = new Rectangle(420, 176, 120, 20), LinkColor = GOLD, TextAlign = ContentAlignment.TopRight, Font = new Font("Segoe UI", 8.5f) };
			change.LinkClicked += delegate { AskServer(); };
			Controls.Add(change);
			var hostButton = Big("HOST", new Rectangle(20, 204, 255, 64));
			hostButton.Font = new Font("Segoe UI", 16f, FontStyle.Bold);
			hostButton.Click += delegate { Launch(Mode.Host); };
			Controls.Add(hostButton);
			var join = Big("BROWSE GAMES", new Rectangle(285, 204, 255, 64));
			join.Font = new Font("Segoe UI", 16f, FontStyle.Bold);
			join.Click += delegate { Launch(Mode.Browse); };
			Controls.Add(join);

			setup.Bounds = new Rectangle(20, 376, 520, 44);
			setup.ForeColor = Color.Silver;
			Controls.Add(setup);
			setupButton.Text = "Finish setup";
			setupButton.Bounds = new Rectangle(20, 424, 320, 30);
			setupButton.FlatStyle = FlatStyle.Flat;
			setupButton.Click += delegate { if (setupButton.Text == PICK_TEXT) PickDownload(); else StartSetup(true); };
			Controls.Add(setupButton);
			var import = new LinkLabel { Text = "Import a character...", Bounds = new Rectangle(20, 350, 200, 24), LinkColor = GOLD };
			import.LinkClicked += delegate { ImportCharacter(); };
			Controls.Add(import);
			var help = new LinkLabel { Text = "How to play", Bounds = new Rectangle(440, 430, 100, 24), LinkColor = GOLD };
			help.LinkClicked += delegate { var file = Path.Combine(root, "HOW TO PLAY.txt"); if (File.Exists(file)) Process.Start(file); };
			Controls.Add(help);

			timer.Interval = 2000;
			timer.Tick += delegate { Refresh2(); };
			timer.Start();
			Refresh2();
			if (a_autoSetup) Shown += delegate { StartSetup(false); };
		}

		GroupBox Box(string a_title, int a_top, int a_height)
		{
			return new GroupBox { Text = a_title, ForeColor = GOLD, BackColor = PANEL, Bounds = new Rectangle(20, a_top, 520, a_height) };
		}

		Button Big(string a_text, Rectangle a_bounds)
		{
			var b = new Button { Text = a_text, Bounds = a_bounds, BackColor = GOLD, ForeColor = BACK, FlatStyle = FlatStyle.Flat, Font = new Font("Segoe UI", 12f, FontStyle.Bold) };
			b.FlatAppearance.BorderSize = 0;
			return b;
		}

		// ---- status ----

		void Refresh2()
		{
			var address = ServerAddress();
			serverLabel.Text = address.Length == 0 ? "No server set yet: click Change server..." : "Server: " + address;
			bool running = Process.GetProcessesByName("steam").Length > 0;
			steam.Text = running ? "Steam is running" : "Steam is not running - start Steam and sign in first";
			steam.ForeColor = running ? Color.LightGreen : Color.Salmon;
			var missing = new List<string>();
			if (!File.Exists(Path.Combine(GameDir, "Fallout4.exe"))) missing.Add("Fallout 4 (Game folder)");
			if (!File.Exists(Path.Combine(GameDir, "f4se_loader.exe")) || !File.Exists(Path.Combine(GameDir, F4SE_DLL))) missing.Add("F4SE");
			if (!File.Exists(Path.Combine(Mo2, @"mods\Address Library for F4SE Plugins\F4SE\Plugins\version-1-11-240-0.bin"))) missing.Add("Address Library");
			if (copying) return;  // the copy shows its own progress
			if (missing.Count > 0 && setupRunning) { SetupStep(); return; }
			setup.Text = missing.Count == 0 ? "Ready to play." : "Missing: " + string.Join(", ", missing.ToArray()) + ". Click Finish setup.";
			setup.ForeColor = missing.Count == 0 ? Color.LightGreen : Color.Salmon;
			setupButton.Text = "Finish setup";
			setupButton.Visible = missing.Count > 0;
			if (missing.Count == 0 && setupRunning) {
				setupRunning = false;
				MessageBox.Show(this, "Setup is done: Fallout 4 Online is ready.\r\n\r\nStart Steam, then click PLAY ON SERVER (or BROWSE GAMES to join a friend's game, or HOST to start your own).", Text);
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

		// ---- launch ----

		enum Mode { Host, Browse, Server }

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

		static bool ValidAddress(string a_address)
		{
			return Regex.IsMatch(a_address, @"^[A-Za-z0-9][A-Za-z0-9.\-]*(:\d{1,5})?$");
		}

		void JoinServer()
		{
			if (ServerAddress().Length == 0 && !AskServer()) return;
			Launch(Mode.Server);
		}

		bool AskServer()
		{
			using (var form = new Form { Text = "Server address", FormBorderStyle = FormBorderStyle.FixedDialog, MinimizeBox = false, MaximizeBox = false, StartPosition = FormStartPosition.CenterParent, ClientSize = new Size(420, 130), BackColor = BACK, ForeColor = Color.White, Font = Font }) {
				var label = new Label { Text = "The server's address, for example myserver.duckdns.org or 203.0.113.7:7779", Bounds = new Rectangle(12, 10, 396, 40) };
				var box = new TextBox { Text = ServerAddress(), Bounds = new Rectangle(12, 52, 396, 26) };
				var ok = new Button { Text = "Save", DialogResult = DialogResult.OK, Bounds = new Rectangle(238, 90, 82, 30), BackColor = GOLD, ForeColor = BACK, FlatStyle = FlatStyle.Flat };
				var cancel = new Button { Text = "Cancel", DialogResult = DialogResult.Cancel, Bounds = new Rectangle(326, 90, 82, 30), FlatStyle = FlatStyle.Flat };
				form.Controls.AddRange(new Control[] { label, box, ok, cancel });
				form.AcceptButton = ok;
				form.CancelButton = cancel;
				while (form.ShowDialog(this) == DialogResult.OK) {
					var address = Clean(box.Text);
					if (!ValidAddress(address)) { MessageBox.Show(this, "That doesn't look like an address. Use a name like myserver.duckdns.org or an IP like 203.0.113.7, optionally with :port.", Text); continue; }
					try {
						File.WriteAllText(ServerFile, "# Fallout 4 Online dedicated server: \"host\" or \"host:port\" (UDP, port 7779 if none)\r\n" + address + "\r\n");
					} catch (Exception e) { MessageBox.Show(this, "Could not save server.txt: " + e.Message, Text); return false; }
					Refresh2();
					return true;
				}
			}
			return false;
		}

		void Launch(Mode a_mode)
		{
			try {
				if (!File.Exists(Path.Combine(GameDir, "f4se_loader.exe"))) { MessageBox.Show(this, setup.Text, Text); return; }
				FixMo2();
				FixGameIni();
				WriteModIni(a_mode);
				var start = new ProcessStartInfo(Path.Combine(Mo2, "ModOrganizer.exe"), "\"moshortcut://:F4SE\"") { WorkingDirectory = Mo2, WindowStyle = ProcessWindowStyle.Minimized, UseShellExecute = true };
				Process.Start(start);
				WindowState = FormWindowState.Minimized;
			} catch (Exception e) {
				MessageBox.Show(this, "Could not start the game: " + e.Message, Text);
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
			File.WriteAllText(iniPath, ini);
			var profile = Path.Combine(Mo2, @"profiles\" + PROFILE);
			Directory.CreateDirectory(profile);
			var list = new StringBuilder("# This file was automatically generated by Mod Organizer.\r\n");
			foreach (var mod in MODS) list.Append("+" + mod + "\r\n");
			File.WriteAllText(Path.Combine(profile, "modlist.txt"), list.ToString());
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

		void WriteModIni(Mode a_mode)
		{
			var values = new Dictionary<string, string>();
			// 0.3.1 wrote the name typed in the launcher: from 0.3.2 the Steam name (empty), once; a name set in game stays.
			if (File.Exists(Settings)) {
				values["sPlayerName"] = "";
				try { File.Delete(Settings); } catch { }
			}
			values["bAutoStart"] = "true";
			values["bOnlineOnly"] = "true";
			values["bHost"] = a_mode == Mode.Host ? "true" : "false";
			values["sJoinCode"] = "";
			// PLAY ON SERVER: the game connects to this address over direct UDP as soon as it starts (Session.cpp), whatever
			// sTransport says; HOST and BROWSE GAMES clear it so they go through Steam as before.
			values["sServerAddress"] = a_mode == Mode.Server ? ServerAddress() : "";
			values["sPassword"] = "";
			values["bOpenBrowser"] = a_mode == Mode.Browse ? "true" : "false";
			if (a_mode == Mode.Host) {
				values["bPublicLobby"] = "true";
				values["sLobbyName"] = "";
			}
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
				setup.Text = "Step 2 of 3: download F4SE (for game version " + GAME_VERSION + ") from the page that opened: Files, Manual download. Waiting for it in Downloads...";
				setup.ForeColor = GOLD;
				if (!openedF4se) { openedF4se = true; Open(F4SE_PAGE); }
				setupButton.Text = PICK_TEXT;
				setupButton.Visible = true;
				return;
			}
			if (!address) {
				setup.Text = "Step 3 of 3: download Address Library (the file for " + GAME_VERSION + " or \"All in one\") from the page that opened. Waiting for it in Downloads...";
				setup.ForeColor = GOLD;
				if (!openedAddress) { openedAddress = true; Open(ADDRESS_PAGE); }
				setupButton.Text = PICK_TEXT;
				setupButton.Visible = true;
				return;
			}
			setupButton.Text = "Finish setup";
			Refresh2();
		}

		static void Open(string a_url)
		{
			try { Process.Start(a_url); } catch { }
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
			using (var pick = new OpenFileDialog { Title = "Pick the F4SE or Address Library download (.7z or .zip)", Filter = "Archives (*.7z;*.zip)|*.7z;*.zip" }) {
				if (pick.ShowDialog(this) != DialogResult.OK) return;
				if (!TakeFrom(pick.FileName, true, true))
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
			setup.Text = "Step 1 of 3: copying your Steam Fallout 4 (your Steam copy is not changed)...";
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
						BeginInvoke((Action)(() => setup.Text = "Step 1 of 3: copying your Steam Fallout 4... " + (d >> 30) + " of " + (need >> 30) + " GB (your Steam copy is not changed)"));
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
}
