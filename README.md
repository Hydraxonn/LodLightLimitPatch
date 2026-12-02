# LodLightLimitPatch

<b>LEGACY ONLY</b>



Fixes LOD light flickering, popping, and disappearing at night in high-density areas and map expansions (Liberty City, San Fierro, Las Venturas, Vice City, etc.).



In vanilla GTA V, the engine hits hardcoded caps on both its LOD light visibility list and the downstream GPU vertex buffers that actually render the lights. Even if you have a large map loaded, roided out gameconfig and all the usual adjusters, anything past 512 point lights per frame gets silently dropped. This ASI patches both bottlenecks cleanly at startup.



I used Liberty City as my example for the screenshots and trailer because it has over 20,000 LOD lights. In theory this will work for any sufficiently dense map mod that regularly exceeds the default 6144 LOD light limit.



<b>What It Patches:</b>

<ul>

<li>LOD Light Visibility List: 6,144 → 65,520 (reallocates the list into a dedicated memory block)</li>

<li>Point Light GPU Vertex Buffer \& Render Cap: 512 → 16,384</li>

<li>Spot Light GPU Vertex Buffer \& Render Cap: 6,144 → 32,768</li>

<li>Capsule Light GPU Vertex Buffer \& Render Cap: 384 → 4,096</li>

</ul>

<b>Features:</b>

<ul>

<li>Version-independent: Uses AOB pattern scanning rather than hardcoded offsets.</li>

<li>Safe fallback: All-or-nothing patching - if a future update changes a signature, the patch aborts cleanly instead of crashing.</li>

<li>Negligible overhead: Adds \~7 MB of VRAM usage total.</li>

<li>Debug HUD: Press CTRL + F12 in-game to toggle a live overlay showing current LOD light counts and vertex buffer patch status (VB: OK).</li>

</ul>



I've been testing this for about a day, so although things were working pretty well for me (b3889) more issues may yet show up. Please comment and tag me if you find anything!



<b>Requirements \& Installation:</b>



Requires Script Hook V (GTA V Legacy).



Drop LodLightLimitPatch.asi into your main GTA V directory.



(Note for map modders: Because vanilla's 512 point-light cap previously hid broken/excessive lights, any glitched ymap lights with extreme falloff radii(like 300m+)will now actually render instead of being culled.)

