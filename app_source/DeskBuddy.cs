// Finds Desk Buddy on the Wi-Fi and opens its controls in their own window.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Net;
using System.Threading.Tasks;
using System.Windows.Forms;
using Microsoft.Win32;

static class DeskBuddy
{
    static readonly string AddressFile =
        Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "address.txt");

    static List<string> Addresses()
    {
        var list = new List<string>();
        try
        {
            // Optional: put a new address in address.txt if it ever changes
            if (File.Exists(AddressFile))
            {
                string saved = File.ReadAllText(AddressFile).Trim();
                if (Uri.CheckHostName(saved) != UriHostNameType.Unknown) list.Add(saved);
            }
        }
        catch (IOException) { }
        catch (UnauthorizedAccessException) { }
        list.Add("deskbuddy.local");
        list.Add("192.168.0.225");
        return list;
    }

    static bool IsBuddy(string address)
    {
        try
        {
            var request = (HttpWebRequest)WebRequest.Create("http://" + address + "/status");
            request.Proxy = null;
            request.Timeout = 5000;
            request.ReadWriteTimeout = 5000;
            using (var response = request.GetResponse())
            using (var reader = new StreamReader(response.GetResponseStream()))
                return reader.ReadToEnd().Contains("\"asleep\"");
        }
        catch (Exception) { return false; }
    }

    static string Find()
    {
        // Try every address at once and use the first that answers
        var checks = new Dictionary<Task<bool>, string>();
        foreach (string address in Addresses())
        {
            string a = address;
            checks[Task.Run(() => IsBuddy(a) || IsBuddy(a))] = a;
        }
        while (checks.Count > 0)
        {
            var tasks = new List<Task<bool>>(checks.Keys);
            var done = tasks[Task.WaitAny(tasks.ToArray())];
            if (done.Result) return "http://" + checks[done] + "/";
            checks.Remove(done);
        }
        return null;
    }

    static void Open(string url)
    {
        foreach (RegistryKey root in new[] { Registry.CurrentUser, Registry.LocalMachine })
            using (var key = root.OpenSubKey(@"SOFTWARE\Microsoft\Windows\CurrentVersion\App Paths\msedge.exe"))
            {
                string edge = key == null ? null : key.GetValue(null) as string;
                if (edge == null || !File.Exists(edge.Trim('"'))) continue;
                Process.Start(edge.Trim('"'), "--app=" + url + " --window-size=480,760");
                return;
            }
        Process.Start(url);
    }

    [STAThread]
    static int Main(string[] args)
    {
        Application.EnableVisualStyles();
        while (true)
        {
            string url = Find();
            if (args.Length > 0 && args[0] == "--check") return url == null ? 1 : 0;
            if (url != null)
            {
                Open(url);
                return 0;
            }
            var answer = MessageBox.Show(
                "I can't find Desk Buddy.\n\nCheck that it's plugged in and that this PC is on the same Wi-Fi. " +
                "If its address changed, save the new one in a file called address.txt next to this app.",
                "Desk Buddy", MessageBoxButtons.RetryCancel, MessageBoxIcon.Information);
            if (answer != DialogResult.Retry) return 1;
        }
    }
}
