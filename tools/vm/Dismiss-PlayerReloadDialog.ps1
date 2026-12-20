# Only dismiss the VMware Player error reporting the unsupported --reload flag.
# The VM's main window and all other dialogs are intentionally left alone.
Add-Type @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class NLPlayerReloadDialog {
 public delegate bool Callback(IntPtr window, IntPtr parameter);
 [DllImport("user32.dll")] static extern bool EnumWindows(Callback callback, IntPtr parameter);
 [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr window, Callback callback, IntPtr parameter);
 [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetWindowText(IntPtr window, StringBuilder text, int count);
 [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr window, StringBuilder text, int count);
 [DllImport("user32.dll")] static extern IntPtr SendMessage(IntPtr window, uint message, IntPtr wParam, IntPtr lParam);
 static string Text(IntPtr window) { var text = new StringBuilder(1024); GetWindowText(window,text,1024); return text.ToString(); }
 public static int Dismiss() {
  int count=0;
  EnumWindows((window,parameter)=> {
   var className=new StringBuilder(64); GetClassName(window,className,64);
   if(Text(window)!="VMware Player" || className.ToString()!="#32770") return true;
   bool target=false; IntPtr button=IntPtr.Zero;
   EnumChildWindows(window,(child,p)=> { var text=Text(child); if(text.Contains("Invalid option") && text.Contains("--reload")) target=true; if(text=="OK") button=child; return true; },IntPtr.Zero);
   if(target && button!=IntPtr.Zero) { SendMessage(button,0xF5,IntPtr.Zero,IntPtr.Zero); ++count; }
   return true;
  },IntPtr.Zero);
  return count;
 }
}
'@
[pscustomobject]@{reloadDialogsClosed=[NLPlayerReloadDialog]::Dismiss()}
