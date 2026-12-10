// Fallout 4 Online launcher: the auto-updater and the crash reports (GPL-3.0). Plain C# 5, as Launcher.cs.
//
// Auto-updater: before each launch the launcher asks GitHub for the newest release of this project. When it is newer than
// this launcher and has an update zip (Fallout4Online-update-vX.Y.Z.zip: the launcher, the plugin and the text files, laid
// out as in the install folder), it downloads it, puts each file in place and starts again. Only files under the
// folders in UPDATABLE are ever written. Without a zip, it says a new version is out and offers the release page.
// Nothing happens while the game runs, and anything that goes wrong just starts the game as it is.
//
// Crash reports: after a crash, the mod leaves F4Multiplayer-crash-*.txt (and its scrubbed report,
// F4Multiplayer-report-*.txt) in Documents\My Games\Fallout4\F4SE. At the next start the launcher sends the new ones to the
// group's server (its web port, POST /crash), where the server's owner reads them. The Windows user name and the PC's
// name are taken out first. Each file goes once.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.IO.Compression;
using System.Net;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Windows.Forms;

namespace Fallout4Online
{
	partial class MainForm
	{
		const string REPO = "bookootv78-lgtm/fallout-4-online";
		const string RELEASES_PAGE = "https://github.com/" + REPO + "/releases/latest";
		const string LATEST_API = "https://api.github.com/repos/" + REPO + "/releases/latest";

		// What an update may replace, relative to the install folder. Never Game\ (the player's own Fallout 4), never saves.
		static readonly string[] UPDATABLE = {
			"Fallout 4 Online.exe", "HOW TO PLAY.txt", "server.txt.example",
			"server.txt",  // 0.4.7: the group's one server: a new address reaches everyone with the next update
			@"MO2\mods\Fallout 4 Online\", @"tools\",
		};

		static void UseModernTls()
		{
			try { ServicePointManager.SecurityProtocol |= (SecurityProtocolType)3072; } catch { }  // TLS 1.2 (.NET 4.8 defaults may lack it)
		}

		static int[] ParseVersion(string a_text)
		{
			var m = Regex.Match(a_text ?? "", @"(\d+)\.(\d+)\.(\d+)");
			if (!m.Success) return null;
			return new[] { int.Parse(m.Groups[1].Value), int.Parse(m.Groups[2].Value), int.Parse(m.Groups[3].Value) };
		}

		internal static bool Newer(string a_candidate, string a_current)
		{
			var c = ParseVersion(a_candidate); var o = ParseVersion(a_current);
			if (c == null || o == null) return false;
			for (int i = 0; i < 3; ++i) if (c[i] != o[i]) return c[i] > o[i];
			return false;
		}

		class Release
		{
			public string Tag, ZipUrl, ShaUrl;
		}

		static string Get(string a_url, int a_timeoutMs)
		{
			var request = (HttpWebRequest)WebRequest.Create(a_url);
			request.UserAgent = "Fallout4Online-Launcher";
			request.Accept = "application/vnd.github+json";
			request.Timeout = a_timeoutMs;
			request.ReadWriteTimeout = a_timeoutMs;
			using (var response = (HttpWebResponse)request.GetResponse())
			using (var reader = new StreamReader(response.GetResponseStream(), Encoding.UTF8)) return reader.ReadToEnd();
		}

		static Release LatestRelease()
		{
			UseModernTls();
			var json = Get(LATEST_API, 6000);
			var tag = Regex.Match(json, "\"tag_name\"\\s*:\\s*\"([^\"]+)\"");
			if (!tag.Success) return null;
			var release = new Release { Tag = tag.Groups[1].Value };
			foreach (Match m in Regex.Matches(json, "\"browser_download_url\"\\s*:\\s*\"([^\"]+)\"")) {
				var url = m.Groups[1].Value;
				// Only this project's own release files.
				if (!url.StartsWith("https://github.com/" + REPO + "/releases/download/", StringComparison.OrdinalIgnoreCase)) continue;
				var name = url.Substring(url.LastIndexOf('/') + 1);
				if (Regex.IsMatch(name, @"^Fallout4Online-update-v[\d.]+\.zip$", RegexOptions.IgnoreCase)) release.ZipUrl = url;
				else if (Regex.IsMatch(name, @"^Fallout4Online-update-v[\d.]+\.zip\.sha256$", RegexOptions.IgnoreCase)) release.ShaUrl = url;
			}
			return release;
		}

		// The launcher left over from the last update, removed (it was still running when it was replaced).
		void CleanOldLauncher()
		{
			try {
				var old = Path.Combine(root, "Fallout 4 Online.old.exe");
				if (File.Exists(old)) File.Delete(old);
			} catch { }
			try {
				var staging = Path.Combine(root, "update");
				if (Directory.Exists(staging)) Directory.Delete(staging, true);
			} catch { }
		}

		// Checks for an update before launching. a_then runs on the window's thread when there is nothing to do (or it failed).
		// With an update it downloads and installs it, then starts the new launcher with the same arguments and closes.
		void CheckForUpdate(Action a_then)
		{
			if (Process.GetProcessesByName("Fallout4").Length > 0) { a_then(); return; }  // the plugin is in use
			setup.Text = "Checking for updates...";
			setup.ForeColor = MUTED;
			var worker = new Thread(delegate() {
				Release release = null;
				try { release = LatestRelease(); } catch { }
				if (release == null || !Newer(release.Tag, VERSION)) { BeginInvoke(a_then); return; }
				if (release.ZipUrl == null) {
					BeginInvoke((Action)delegate {
						Opacity = 1; ShowInTaskbar = true;
						var answer = MessageBox.Show(this, "Fallout 4 Online " + release.Tag.Replace("-online", "") + " is out (you have v" + VERSION + ").\r\n\r\nOpen the download page?", Text, MessageBoxButtons.YesNo);
						if (answer == DialogResult.Yes) Open(RELEASES_PAGE);
						a_then();
					});
					return;
				}
				BeginInvoke((Action)delegate {
					Opacity = 1; ShowInTaskbar = true;
					setup.Text = "Updating to " + release.Tag.Replace("-online", "") + "... (this takes a few seconds)";
					mainButton.Text = "UPDATING..."; mainButton.Enabled = false; mainButton.Invalidate();
				});
				string error = null;
				try { InstallUpdate(release); } catch (Exception e) { error = e.Message; }
				BeginInvoke((Action)delegate {
					if (error != null) {
						setup.Text = "The update didn't work (" + error + "). Starting the version you have.";
						setup.ForeColor = BAD;
						UpdateMain();
						a_then();
						return;
					}
					Restart();
				});
			});
			worker.IsBackground = true;
			worker.Start();
		}

		void InstallUpdate(Release a_release)
		{
			var staging = Path.Combine(root, "update");
			if (Directory.Exists(staging)) Directory.Delete(staging, true);
			Directory.CreateDirectory(staging);
			var zip = Path.Combine(staging, "update.zip");
			using (var web = new WebClient()) {
				web.Headers[HttpRequestHeader.UserAgent] = "Fallout4Online-Launcher";
				web.DownloadFile(a_release.ZipUrl, zip);
				if (a_release.ShaUrl != null) {
					var expected = Regex.Match(web.DownloadString(a_release.ShaUrl), "[0-9a-fA-F]{64}").Value.ToLowerInvariant();
					string actual;
					using (var sha = System.Security.Cryptography.SHA256.Create())
					using (var stream = File.OpenRead(zip)) actual = BitConverter.ToString(sha.ComputeHash(stream)).Replace("-", "").ToLowerInvariant();
					if (expected.Length == 0 || expected != actual) throw new Exception("the download was damaged");
				}
			}
			// Everything is checked before anything is written: a zip with a file outside UPDATABLE changes nothing.
			var files = new List<KeyValuePair<ZipArchiveEntry, string>>();
			using (var archive = ZipFile.OpenRead(zip)) {
				foreach (var entry in archive.Entries) {
					if (entry.FullName.EndsWith("/") || entry.FullName.EndsWith("\\")) continue;  // a folder
					var relative = entry.FullName.Replace('/', '\\');
					var target = Path.GetFullPath(Path.Combine(root, relative));
					if (!target.StartsWith(root + "\\", StringComparison.OrdinalIgnoreCase)) throw new Exception("a file outside the folder");
					var inside = target.Substring(root.Length + 1);
					bool allowed = false;
					foreach (var path in UPDATABLE) {
						if (path.EndsWith("\\") ? inside.StartsWith(path, StringComparison.OrdinalIgnoreCase) : inside.Equals(path, StringComparison.OrdinalIgnoreCase)) allowed = true;
					}
					if (!allowed) throw new Exception("a file the updater may not change: " + inside);
					files.Add(new KeyValuePair<ZipArchiveEntry, string>(entry, target));
				}
				if (files.Count == 0) throw new Exception("the update was empty");
				var self = Application.ExecutablePath;
				foreach (var file in files) {
					Directory.CreateDirectory(Path.GetDirectoryName(file.Value));
					var temp = file.Value + ".new";
					file.Key.ExtractToFile(temp, true);
					if (string.Equals(file.Value, self, StringComparison.OrdinalIgnoreCase)) {
						// A running exe can't be overwritten, but it can be renamed out of the way.
						var old = Path.Combine(root, "Fallout 4 Online.old.exe");
						if (File.Exists(old)) File.Delete(old);
						File.Move(self, old);
					} else if (File.Exists(file.Value)) {
						File.Delete(file.Value);
					}
					File.Move(temp, file.Value);
				}
			}
		}

		void Restart()
		{
			try {
				var args = new List<string>();
				foreach (var arg in Environment.GetCommandLineArgs()) args.Add("\"" + arg + "\"");
				if (args.Count > 0) args.RemoveAt(0);
				Process.Start(new ProcessStartInfo(Path.Combine(root, "Fallout 4 Online.exe"), string.Join(" ", args.ToArray())) { WorkingDirectory = root, UseShellExecute = false });
			} catch { }
			Close();
		}

		// ---- crash reports ----

		static string F4seFolder()
		{
			return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), @"My Games\Fallout4\F4SE");
		}

		string SentFile { get { return Path.Combine(root, "crash-reports-sent.txt"); } }

		// The user's and the PC's names out of a report (the mod's own report has them out already; its crash file may not).
		static string Scrub(string a_text)
		{
			foreach (var pair in new[] {
				new KeyValuePair<string, string>(Environment.UserName, "<you>"),
				new KeyValuePair<string, string>(Environment.MachineName, "<pc>"),
			}) {
				if (!string.IsNullOrEmpty(pair.Key) && pair.Key.Length >= 2) a_text = Regex.Replace(a_text, Regex.Escape(pair.Key), pair.Value, RegexOptions.IgnoreCase);
			}
			return a_text;
		}

		// Sends the crash reports not sent yet to the server's web port, on a thread of its own (the game starts meanwhile).
		void SendCrashReports()
		{
			var address = ServerAddress();
			if (address.Length == 0) return;
			var host = address; var port = 7779;
			var colon = address.LastIndexOf(':');
			if (colon > 0) { int.TryParse(address.Substring(colon + 1), out port); host = address.Substring(0, colon); }
			var sentFile = SentFile;
			var worker = new Thread(delegate() {
				try {
					var folder = F4seFolder();
					if (!Directory.Exists(folder)) return;
					var sent = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
					if (File.Exists(sentFile)) foreach (var line in File.ReadAllLines(sentFile)) sent.Add(line.Trim());
					var fresh = new List<FileInfo>();
					foreach (var pattern in new[] { "F4Multiplayer-crash-*.txt", "F4Multiplayer-report-*.txt" }) {
						foreach (var file in new DirectoryInfo(folder).GetFiles(pattern)) {
							if (!sent.Contains(file.Name) && (DateTime.Now - file.LastWriteTime).TotalDays < 14) fresh.Add(file);
						}
					}
					fresh.Sort(delegate(FileInfo a_l, FileInfo a_r) { return a_l.LastWriteTime.CompareTo(a_r.LastWriteTime); });
					int tries = 0;
					foreach (var file in fresh) {
						if (++tries > 4) break;  // a few a start, the rest next time
						var text = File.ReadAllText(file.FullName);
						if (text.Length > 900 * 1024) text = text.Substring(text.Length - 900 * 1024);  // the end matters most
						var body = "Fallout 4 Online crash report\r\nlauncher: v" + VERSION + "\r\nfile: " + file.Name + "\r\nwritten: " + file.LastWriteTime.ToString("yyyy-MM-dd HH:mm:ss") +
							"\r\n\r\n" + Scrub(text);
						var request = (HttpWebRequest)WebRequest.Create("http://" + host + ":" + port + "/crash");
						request.Method = "POST";
						request.ContentType = "text/plain; charset=utf-8";
						request.UserAgent = "Fallout4Online-Launcher";
						request.Timeout = 8000;
						request.ReadWriteTimeout = 8000;
						var bytes = Encoding.UTF8.GetBytes(body);
						request.ContentLength = bytes.Length;
						using (var stream = request.GetRequestStream()) stream.Write(bytes, 0, bytes.Length);
						using (var response = (HttpWebResponse)request.GetResponse()) {
							if (response.StatusCode == HttpStatusCode.OK) File.AppendAllText(sentFile, file.Name + "\r\n");
						}
					}
				} catch { }  // the server is away, or has no web port: next time
			});
			worker.IsBackground = false;  // finishes its few seconds even if the window closes
			worker.Start();
		}
	}
}
