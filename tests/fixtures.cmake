file(MAKE_DIRECTORY "${Output}")
function(ffmpeg)
    execute_process(COMMAND "${FFmpeg}" -hide_banner -loglevel error -y ${ARGN} COMMAND_ERROR_IS_FATAL ANY)
endfunction()
ffmpeg(
    -f lavfi -i "color=black:size=160x96:rate=25:duration=1.24"
    -f lavfi -i "color=white:size=160x96:rate=25:duration=1.16"
    -f lavfi -i "sine=frequency=440:sample_rate=48000:duration=2.40"
    -filter_complex "[0:v][1:v]concat=n=2:v=1:a=0[v]"
    -map "[v]" -map 2:a -c:v mpeg4 -g 25 -bf 2 -sc_threshold 1000000000
    -c:a aac -b:a 96k -metadata encoder=CyVideoLabFixture "${Output}/cut.mp4")
ffmpeg(-i "${Output}/cut.mp4" -map 0 -c copy "${Output}/cut.mov")
ffmpeg(-i "${Output}/cut.mp4" -map 0 -c copy "${Output}/cut.mkv")
ffmpeg(-f lavfi -i "testsrc2=size=160x96:rate=25:duration=1.6"
    -vf "setpts=PTS+gte(N\\,20)*10" -fps_mode vfr -c:v mpeg4 "${Output}/gap.mp4")
set(object_base "color=0x556477:size=160x96:rate=25:duration=0.76,drawgrid=width=27:height=17:thickness=1:color=0x485669")
set(object_pattern "color=white:size=22x28:rate=25:duration=0.76,drawbox=x=3:y=4:w=16:h=20:t=fill:color=0xcccccc")
ffmpeg(-f lavfi -i "${object_base}" -f lavfi -i "${object_pattern}"
    -filter_complex "[0:v][1:v]overlay=x=20+5*(n-1):y=32" -c:v ffv1 "${Output}/object_present.mkv")
ffmpeg(-f lavfi -i "${object_base}" -f lavfi -i "${object_pattern}"
    -filter_complex "[0:v][1:v]overlay=x=20+5*(n-1):y=32:enable=lt(n\\,10)" -c:v ffv1 "${Output}/object_removed.mkv")
