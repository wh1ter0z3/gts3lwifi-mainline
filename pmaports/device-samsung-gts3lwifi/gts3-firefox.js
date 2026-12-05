// Galaxy Tab S3: Firefox's defaults for this tablet (the device package)
//
// WebRender on the GPU (Adreno 530, Mesa freedreno): Firefox otherwise
// picks its software renderer on this GPU, and pages scroll and draw on the
// CPU (a browser speed test went from 12 to 144 Mbit/s with this on,
// issue #23). A default: about:config still changes it.
pref("gfx.webrender.all", true);
