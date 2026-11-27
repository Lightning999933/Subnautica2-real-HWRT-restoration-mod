# Subnautica2-real-HWRT-restoration-mod
uses the base UE 5.7.4 engines shader files to restore the files that were removed from the game when the developers shipped

# This mod actually Restores HW lumen into the game
### there are a lot of mods for various UE5 games that claim to enable HW lumen - HW RT, i am mostly referring to engine.ini tweaks that contain CVAR's such as r.Lumen.HardwareRayTracing set to 1 (enable)
the issue is that most of these games DO NOT SHIP with the files necessary for HWRT to actually enable, when you enter this command in this games via the console, you will notice that there is a large stutter, and neither the output image nor the performance change, this is because since the files needed for HWRT arent present, the engine decides to 'no-op' it instead o freezing/crashing, the game still uses SW lumen, as can be confirmed by lumens debug veiw (r.lumen.visualize 1) 

# Known issues:
HWRT doesnt yet work properly with the games customized volumetric fog
HW megalights when enabled will A: be extremely noisy, B: have major artifacting, i do not recomend using it
the RT scene isnt always correct when it comes to terrain, eg: theres a hole on the seafloor that leads into a cave system, the RT scene doesnt contain the hole, this causes inacurate lighting

# Things that require testing:
compatibility with non AMD RDNA 4 GPU's (probably wont be an issues tbh)
compatibility with the non experimental branch of the game, the mod has only been tested on the experimental branch of the game, which uses UE 5.7.4, if the "stable branch" of the game doesnt use 5.7.4 then it will most certainly not work.

# How To Install:
## Pre Requisites:
an installed copy of the game
the UE 5.7.4 editor installed on your computer (this is because one of the files required for the mod to work cannot be uploaded to github due to licensing, and must therefore be built locally) note: this is free, you just need to have an EGL/EGS account and enough free space
then: extract the contents of the "subnautica2 HWRTmod-github.zip" (NOTE: that you might need to use winrar or 7zip to do this due to the compression technique involved) to the games main folder (should just work)
then: extract the "HWRT-CacheBuilder.zip" run the .CMD file, find the main folder of your games installation, and where you installed the editor, and have it build the shaders
### for the HWRT mod to become active the game must be launched with the "launch-HWRT.cmd" 
once in game pressing F8/F9 should enable and disable HWRT at runtime however,  ***I recomend using a console unlocker mod because it will allow you to access more configuration and debug options***

lets finish with a confession: this mod is vibe coded, even though i myself have quite a bit of experience configuring lumen, VSM, etc to get better visual quality from them..
(OpenAI codex to be specific)
