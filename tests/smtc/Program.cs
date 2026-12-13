// Publishes a temporary, silent SMTC session. No audio source or audio output.
using System;
using System.Threading;
using Windows.Media;
using Windows.Media.Playback;
using Windows.Media.Control;

using var player = new MediaPlayer();
player.CommandManager.IsEnabled = false;
var controls = player.SystemMediaTransportControls;
var display = controls.DisplayUpdater;
var at = TimeSpan.FromSeconds(100);
int track = 0;
const string tag = "MediaPanel.SelfTest.4291";
void Update() {
    display.Type = MediaPlaybackType.Music;
    display.MusicProperties.Title = tag + "." + track;
    display.Update();
    controls.UpdateTimelineProperties(new SystemMediaTransportControlsTimelineProperties {
        StartTime=TimeSpan.Zero, EndTime=TimeSpan.FromMinutes(4),
        MinSeekTime=TimeSpan.Zero, MaxSeekTime=TimeSpan.FromMinutes(4), Position=at
    });
}
controls.IsPlayEnabled = controls.IsPauseEnabled = controls.IsNextEnabled = controls.IsPreviousEnabled = true;
controls.ButtonPressed += (_, e) => {
    Console.WriteLine(e.Button);
    switch (e.Button) {
        case SystemMediaTransportControlsButton.Play: controls.PlaybackStatus = MediaPlaybackStatus.Playing; break;
        case SystemMediaTransportControlsButton.Pause: controls.PlaybackStatus = MediaPlaybackStatus.Paused; break;
        case SystemMediaTransportControlsButton.Next: ++track; Update(); break;
        case SystemMediaTransportControlsButton.Previous: --track; Update(); break;
    }
};
controls.PlaybackPositionChangeRequested += (_, e) => {
    at=e.RequestedPlaybackPosition;
    Console.WriteLine("Seek " + (int)at.TotalSeconds);
    Update();
};
controls.IsEnabled=true;
controls.PlaybackStatus=MediaPlaybackStatus.Paused;
Update();
try {
    var manager=await GlobalSystemMediaTransportControlsSessionManager.RequestAsync();
    for (int i=0;i<20;i++) {
        foreach (var s in manager.GetSessions()) {
            if ((await s.TryGetMediaPropertiesAsync())?.Title==tag+".0") {
                Console.WriteLine("Ready");
                Console.Out.Flush();
                Console.ReadLine();
                return;
            }
        }
        Thread.Sleep(100);
    }
    Console.WriteLine("Unavailable");
} finally {
    controls.PlaybackStatus=MediaPlaybackStatus.Closed;
    controls.IsEnabled=false;
}
