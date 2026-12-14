// Publishes a temporary, silent SMTC session. No audio source or audio output.
using System;
using System.Threading;
using Windows.Media;
using Windows.Media.Playback;
using Windows.Media.Control;
using Windows.Storage.Streams;
using Windows.Graphics.Imaging;

using var player = new MediaPlayer();
player.CommandManager.IsEnabled = false;
var controls = player.SystemMediaTransportControls;
var display = controls.DisplayUpdater;
var at = TimeSpan.FromSeconds(100);
int track = 0;
const string tag = "Закат над горами · 4291";
// Synthetic album cover. Track 1 deliberately omits it.
using var art = new InMemoryRandomAccessStream();
var encoder = await BitmapEncoder.CreateAsync(BitmapEncoder.PngEncoderId,art);
var pixels = new byte[400*400*4];
for (int y=0;y<400;y++) for (int x=0;x<400;x++) {
    int i=(y*400+x)*4;
    int r=39+y*205/220,g=46+y*101/220,b=99+y*26/220;
    if ((x-245)*(x-245)+(y-157)*(y-157)<64*64) (r,g,b)=(255,225,164);
    for (int layer=0;layer<5;layer++) {
        double u=x*.016+layer*2.7;
        if (y>192+layer*36+Math.Sin(u)*28+Math.Sin(u*2.2)*12+Math.Sin(u*4)*4)
            (r,g,b)=(152-layer*34,93-layer*15,134-layer*18);
    }
    pixels[i]=(byte)r; pixels[i+1]=(byte)g; pixels[i+2]=(byte)b; pixels[i+3]=255;
}
encoder.SetPixelData(BitmapPixelFormat.Rgba8,BitmapAlphaMode.Ignore,400,400,96,96,pixels);
await encoder.FlushAsync();
art.Seek(0);
var image=RandomAccessStreamReference.CreateFromStream(art);
// A 16:9 video thumbnail for the same sizing path as a browser media session.
using var videoArt = new InMemoryRandomAccessStream();
var wideEncoder = await BitmapEncoder.CreateAsync(BitmapEncoder.PngEncoderId,videoArt);
wideEncoder.SetPixelData(BitmapPixelFormat.Rgba8,BitmapAlphaMode.Ignore,400,225,96,96,
    pixels[(90*400*4)..(315*400*4)]);
await wideEncoder.FlushAsync();
videoArt.Seek(0);
var wideImage=RandomAccessStreamReference.CreateFromStream(videoArt);
void Update() {
    display.Type = MediaPlaybackType.Music;
    display.MusicProperties.Title = tag + "." + track;
    display.Thumbnail=track==0?image:track==2?wideImage:null;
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
