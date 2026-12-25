// What this app asks the TV's owner to approve. It is unsigned: LG firmware now rejects the public
// test certificate that older open-source remotes attach ("403 blacklisted certificate").
#pragma once
static const char TV_MANIFEST[] = // what earlier versions paired with; it has to stay the same for them
    "{\"appVersion\":\"0.1.0\",\"manifestVersion\":1,\"permissions\":["
    "\"LAUNCH\",\"CONTROL_AUDIO\",\"CONTROL_DISPLAY\",\"CONTROL_INPUT_TV\",\"CONTROL_POWER\",\"CONTROL_TV_SCREEN\","
    "\"READ_INPUT_DEVICE_LIST\",\"READ_POWER_STATE\",\"READ_RUNNING_APPS\",\"READ_SETTINGS\"]}";
static const char TV_MANIFEST_2[] =                 // adds remote buttons and the list of installed apps
    "{\"appVersion\":\"0.2.0\",\"manifestVersion\":1,\"permissions\":["
    "\"LAUNCH\",\"CONTROL_AUDIO\",\"CONTROL_DISPLAY\",\"CONTROL_INPUT_TV\",\"CONTROL_POWER\",\"CONTROL_TV_SCREEN\","
    "\"CONTROL_MOUSE_AND_KEYBOARD\",\"CONTROL_INPUT_MEDIA_PLAYBACK\",\"READ_INSTALLED_APPS\","
    "\"READ_INPUT_DEVICE_LIST\",\"READ_POWER_STATE\",\"READ_RUNNING_APPS\",\"READ_SETTINGS\"]}";
