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
