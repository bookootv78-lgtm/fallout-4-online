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
[assembly: System.Reflection.AssemblyVersion("0.4.2.0")]

namespace Fallout4Online
{
	static class Program
	{
		[STAThread]
		static void Main()
		{
			Application.EnableVisualStyles();
			Application.SetCompatibleTextRenderingDefault(false);
			Application.Run(new MainForm());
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
		readonly Button setupButton = new Button();
		readonly System.Windows.Forms.Timer timer = new System.Windows.Forms.Timer();

		static readonly Color BACK = Color.FromArgb(18, 28, 42), PANEL = Color.FromArgb(28, 42, 62), GOLD = Color.FromArgb(240, 200, 40);

		public MainForm()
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
			var hostButton = Big("HOST", new Rectangle(20, 100, 520, 110));
			hostButton.Font = new Font("Segoe UI", 20f, FontStyle.Bold);
			hostButton.Click += delegate { Launch(Mode.Host); };
			Controls.Add(hostButton);
			var join = Big("JOIN", new Rectangle(20, 230, 520, 110));
			join.Font = new Font("Segoe UI", 20f, FontStyle.Bold);
			join.Click += delegate { Launch(Mode.Browse); };
			Controls.Add(join);

			setup.Bounds = new Rectangle(20, 376, 520, 44);
			setup.ForeColor = Color.Silver;
			Controls.Add(setup);
			setupButton.Text = "Copy my Steam Fallout 4 into this folder...";
			setupButton.Bounds = new Rectangle(20, 424, 320, 30);
			setupButton.FlatStyle = FlatStyle.Flat;
			setupButton.Click += delegate { CopyGame(); };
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
			bool running = Process.GetProcessesByName("steam").Length > 0;
			steam.Text = running ? "Steam is running" : "Steam is not running - start Steam and sign in first";
			steam.ForeColor = running ? Color.LightGreen : Color.Salmon;
			var missing = new List<string>();
			if (!File.Exists(Path.Combine(GameDir, "Fallout4.exe"))) missing.Add("Fallout 4 (Game folder)");
			if (!File.Exists(Path.Combine(GameDir, "f4se_loader.exe"))) missing.Add("F4SE (f4se_loader.exe in Game)");
			if (!File.Exists(Path.Combine(Mo2, @"mods\Address Library for F4SE Plugins\F4SE\Plugins\version-1-11-240-0.bin"))) missing.Add("Address Library (see HOW TO PLAY)");
			setup.Text = missing.Count == 0 ? "Ready to play." : "Missing: " + string.Join(", ", missing.ToArray()) + ". See How to play.";
			setup.ForeColor = missing.Count == 0 ? Color.LightGreen : Color.Salmon;
			setupButton.Visible = !File.Exists(Path.Combine(GameDir, "Fallout4.exe"));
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

		enum Mode { Host, Browse }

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
					File.SetLastWriteTime(target, DateTime.Now);  // the newest save: it loads on the next HOST or JOIN
					var cosave = Path.ChangeExtension(pick.FileName, ".f4se");
					if (File.Exists(cosave)) File.Copy(cosave, Path.Combine(saves, name + ".f4se"), true);
					MessageBox.Show(this, "Copied. Your original save was not changed.\r\nIt loads the next time you click HOST or JOIN.\r\n\r\n" +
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
			values["sServerAddress"] = "";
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

		// ---- a friend's first setup: their own Steam Fallout 4 copied into Game ----

		void CopyGame()
		{
			string source = null;
			foreach (var key in new[] { @"SOFTWARE\WOW6432Node\Bethesda Softworks\Fallout4", @"SOFTWARE\Bethesda Softworks\Fallout4" }) {
				using (var k = Registry.LocalMachine.OpenSubKey(key)) {
					var v = k == null ? null : k.GetValue("installed path") as string;
					if (v != null && File.Exists(Path.Combine(v, "Fallout4.exe"))) { source = v; break; }
				}
			}
			if (source == null || MessageBox.Show(this, "Copy Fallout 4 from\r\n" + source + "\r\ninto this folder's Game folder? (about 30-40 GB; your Steam copy is not changed)", Text, MessageBoxButtons.YesNo) != DialogResult.Yes) {
				using (var pick = new FolderBrowserDialog { Description = "Pick your Steam Fallout 4 folder (the one with Fallout4.exe)" }) {
					if (pick.ShowDialog(this) != DialogResult.OK) return;
					source = pick.SelectedPath;
				}
			}
			if (!File.Exists(Path.Combine(source, "Fallout4.exe"))) { MessageBox.Show(this, "That folder has no Fallout4.exe.", Text); return; }
			if (Path.GetFullPath(source).TrimEnd('\\').Equals(GameDir, StringComparison.OrdinalIgnoreCase)) return;
			setupButton.Enabled = false;
			var worker = new Thread(() => {
				string result;
				try {
					int files = 0;
					foreach (var file in Directory.GetFiles(source, "*", SearchOption.AllDirectories)) {
						var target = Path.Combine(GameDir, file.Substring(source.TrimEnd('\\').Length + 1));
						Directory.CreateDirectory(Path.GetDirectoryName(target));
						if (!File.Exists(target)) File.Copy(file, target);
						if (++files % 50 == 0) { int n = files; BeginInvoke((Action)(() => setup.Text = "Copying Fallout 4... " + n + " files")); }
					}
					File.WriteAllText(Path.Combine(GameDir, "steam_appid.txt"), "377160");
					result = "Fallout 4 copied. Now add F4SE and the Address Library (How to play, steps 3-4).";
				} catch (Exception e) {
					result = "The copy stopped: " + e.Message;
				}
				BeginInvoke((Action)(() => { setupButton.Enabled = true; MessageBox.Show(this, result, Text); Refresh2(); }));
			});
			worker.IsBackground = true;
			worker.Start();
		}
	}
}
