"""Count received Picobrain UVC frame markers in an OBS recording."""
import argparse
import json
from pathlib import Path
from statistics import median
import subprocess


WIDTH, HEIGHT = 320, 240
CELLS = 20


def frame_marker(data):
    # Sample inside each cell, away from edges and video encoder ringing.
    samples = [
        median(data[y*WIDTH+x] for y in (2, 3, 4, 5)
               for x in range(cell*16+6, cell*16+10))
        for cell in range(CELLS)
    ]
    black = (samples[0]+samples[2])/2
    white = (samples[1]+samples[19])/2
    if white-black < 90 or abs(samples[0]-samples[2]) > 30 or abs(samples[1]-samples[19]) > 30:
        return None
    threshold = (black+white)/2
    return sum((samples[cell+3] > threshold) << cell for cell in range(16))


def read_exact(stream, size):
    data = bytearray()
    while len(data) < size:
        chunk = stream.read(size-len(data))
        if not chunk:
            break
        data.extend(chunk)
    return data


def detect_frames(path):
    metadata = subprocess.check_output([
        "ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries",
        "stream=width,height:frame=best_effort_timestamp_time", "-of", "json", "-i", path,
    ])
    recording = json.loads(metadata)
    if [(s["width"], s["height"]) for s in recording["streams"]] != [(WIDTH, HEIGHT)]:
        raise ValueError("Record with OBS canvas and output resolution both set to 320x240.")
    times = [float(frame["best_effort_timestamp_time"]) for frame in recording["frames"]]
    if not times:
        return []
    with subprocess.Popen([
        "ffmpeg", "-nostdin", "-v", "error", "-i", path, "-map", "0:v:0",
        "-pix_fmt", "gray", "-fps_mode", "passthrough", "-f", "rawvideo", "pipe:1",
    ], stdout=subprocess.PIPE) as ffmpeg:
        assert ffmpeg.stdout is not None
        detected = []
        for timestamp in times:
            frame = read_exact(ffmpeg.stdout, WIDTH*HEIGHT)
            if len(frame) != WIDTH*HEIGHT:
                raise ValueError("OBS recording ended before its last video timestamp")
            marker = frame_marker(frame)
            if marker is None:
                continue
            if not detected or detected[-1][1] != marker:
                detected.append((timestamp, marker))
        if ffmpeg.stdout.read(1):
            ffmpeg.kill()
            raise ValueError("OBS recording has video frames without timestamps")
        if ffmpeg.wait():
            raise ValueError("OBS recording timestamps and decoded frames do not match")
    return detected


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("recording", type=Path)
    args = parser.parse_args()
    try:
        markers = detect_frames(args.recording)
        if len(markers) < 2:
            raise ValueError("No continuous frame markers. Enable DEBUG INFO and record the full UVC source.")
        intervals = [b[0]-a[0] for a, b in zip(markers, markers[1:])]
        steps = [(b[1]-a[1]) & 0xffff for a, b in zip(markers, markers[1:])]
        if any(step > 300 for step in steps):
            raise ValueError("The recording contains a marker reset or an unreadable section.")
        duration = markers[-1][0]-markers[0][0]
        if duration <= 0:
            raise ValueError("The recording does not have usable frame timestamps.")
    except (KeyError, OSError, ValueError, subprocess.SubprocessError) as error:
        parser.exit(1, f"{error}\n")
    print(f"Observed {len(markers)} distinct UVC frames over {duration:.3f} s: "
          f"{(len(markers)-1)/duration:.3f} fps")
    print(f"{sum(steps)-len(steps)} missing marker numbers, "
          f"{median(intervals)*1000:.1f} ms median and {max(intervals)*1000:.1f} ms longest gap")


if __name__ == "__main__":
    main()
