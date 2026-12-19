"""Verify FLAC metadata in the finished Windows CLI using an independent reader."""
import base64
from pathlib import Path
import subprocess
from mutagen.flac import FLAC, Picture
from mutagen.id3 import ID3

source = Path("Track 24.flac")
audio = FLAC(source)
lyrics = "[00:01.20]Canción\n[00:02.30]東京"
audio.update({"title": "Canción 東京", "artist": "Música", "album": "Álbum",
              "albumartist": "Grupo", "tracknumber": "3", "tracktotal": "12",
              "discnumber": "1", "totaldiscs": "2", "date": "2025-03-04",
              "genre": "Pop", "lyrics": lyrics, "comment": "Texto ü",
              "musicbrainz_albumid": "test-id", "composer": "Autor"})
png = base64.b64decode("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mNk+A8AAQUBAScY42YAAAAASUVORK5CYII=")
for kind in (4, 3):
    image = Picture()
    image.type, image.mime = kind, "image/png"
    image.data = png if kind == 3 else png + b"back"
    audio.add_picture(image)
audio.save()

def encode(*options):
    subprocess.run(["dist/flame.exe", "--cbr", "-b", "160", *options,
                    str(source), "tagged.mp3"], check=True, timeout=60)
    return ID3("tagged.mp3", translate=False)

tags = encode()
print(tags.pprint())
assert tags.version[:2] == (2, 4)
for key, value in {"TIT2": "Canción 東京", "TPE1": "Música", "TALB": "Álbum",
                   "TPE2": "Grupo", "TRCK": "3/12", "TPOS": "1/2",
                   "TDRC": "2025-03-04", "TCON": "Pop", "TCOM": "Autor",
                   "TXXX:MusicBrainz Album Id": "test-id"}.items():
    assert str(tags[key]) == value, key
assert tags.getall("USLT")[0].text == lyrics
assert tags.getall("COMM")[0].text == ["Texto ü"]
cover, = tags.getall("APIC")
assert cover.type == 3 and cover.data == png and cover.mime == "image/png"
assert str(encode("--tt", "Override")["TIT2"]) == "Override"

# Exercise Windows wide paths from a Unicode process, including redirected logs.
folder = Path("Música de Ángel – León 東京")
folder.mkdir(exist_ok=True)
src = source.rename(folder / "01 - Mañana, pingüino y café (áéíóú).flac")
dst = folder / "Canción española – 東京.mp3"
result = subprocess.run(["dist/flame.exe", "--cbr", "-b", "160", "--tt",
                         "Árbol, corazón y ñ", str(src), str(dst)],
                        capture_output=True, check=True, timeout=60)
assert src.name.encode() in result.stderr and dst.name.encode() in result.stderr
unicode_tags = ID3(dst)
assert str(unicode_tags["TIT2"]) == "Árbol, corazón y ñ"
assert str(unicode_tags["TPE1"]) == "Música"
assert unicode_tags.getall("APIC")[0].data == png
assert unicode_tags.getall("USLT")[0].text == lyrics
decoded = folder / "Prueba de decodificación.wav"
subprocess.run(["dist/flame.exe", "--decode", str(dst), str(decoded)], check=True)
assert decoded.stat().st_size > 300000
subprocess.run(["dist/flame.exe", "--cbr", "-b", "160", str(decoded),
                str(folder / "Última canción.mp3")], check=True)

# Simulate Explorer dropping two files, then a mixed batch with a bad input.
def drop(*paths, expected=0):
    proc = subprocess.run(["dist/flame.exe", *[str(p.resolve()) for p in paths]],
                          timeout=90)
    assert proc.returncode == expected, proc.returncode

other = Path("Otra carpeta")
other.mkdir()
second = other / "02 - Sol & mar 100%.FLAC"
second.write_bytes(src.read_bytes())
song = FLAC(second)
song["title"] = "Segunda canción"
song.clear_pictures()
song.save()
original = second.read_bytes()
drop(src, second)
assert second.read_bytes() == original
first_mp3 = src.with_suffix(".mp3")
second_mp3 = second.with_suffix(".mp3")
assert str(ID3(first_mp3)["TIT2"]) == "Canción 東京"
assert ID3(first_mp3).getall("APIC")[0].data == png
assert str(ID3(second_mp3)["TIT2"]) == "Segunda canción"
assert not ID3(second_mp3).getall("APIC")
first_mp3.write_bytes(b"keep existing output")
bad = other / "broken.flac"
bad.write_bytes(b"not audio")
drop(src, bad, decoded, expected=1)
assert first_mp3.read_bytes() == b"keep existing output"
assert decoded.with_suffix(".mp3").stat().st_size > 10000
assert not bad.with_suffix(".mp3").exists()
assert not list(other.glob("flm*.tmp"))
explicit = other / "explicit.mp3"
drop(src, explicit)
assert str(ID3(explicit)["TIT2"]) == "Canción 東京"
