/* FLAME Windows CLI, 2026-12-18. LGPL-2.0-or-later.
 * Import native FLAC metadata before the encoder sizes the ID3 tag. */
#include <FLAC/metadata.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

extern int flame_tag_missing(lame_t, const char *);
extern int flame_tag_text(lame_t, const char *, const char *, const char *);

static const char *
flac_value(const FLAC__StreamMetadata *block, const char *key)
{
    int i = FLAC__metadata_object_vorbiscomment_find_entry_from(block, 0, key);
    if (i >= 0) {
        const FLAC__StreamMetadata_VorbisComment_Entry *e =
            &block->data.vorbis_comment.comments[i];
        const char *p = (const char *)e->entry;
        if (p && e->length > strlen(key)+1 && strlen(p) == e->length)
            return p + strlen(key) + 1;
    }
    return NULL;
}

static void
flac_comments(lame_t gf, const FLAC__StreamMetadata *block)
{
    static const struct { const char *key, *frame; } map[] = {
        {"TITLE","TIT2"}, {"ARTIST","TPE1"}, {"ALBUM","TALB"},
        {"ALBUMARTIST","TPE2"}, {"ALBUM ARTIST","TPE2"}, {"GENRE","TCON"},
        {"DATE","TDRC"}, {"YEAR","TDRC"}, {"ORIGINALDATE","TDOR"},
        {"COMPOSER","TCOM"}, {"LYRICIST","TEXT"}, {"CONDUCTOR","TPE3"},
        {"COPYRIGHT","TCOP"}, {"LABEL","TPUB"}, {"ORGANIZATION","TPUB"},
        {"ISRC","TSRC"}, {"BPM","TBPM"}, {"LANGUAGE","TLAN"},
        {"ARTISTSORT","TSOP"}, {"ALBUMSORT","TSOA"}, {"TITLESORT","TSOT"},
        {"COMMENT","COMM"}, {"DESCRIPTION","COMM"},
        {"LYRICS","USLT"}, {"UNSYNCEDLYRICS","USLT"},
        {"UNSYNCED LYRICS","USLT"}, {"SYNCEDLYRICS","USLT"},
        {"TRACKNUMBER","TRCK"}, {"DISCNUMBER","TPOS"},
        {"MUSICBRAINZ_ALBUMID","MusicBrainz Album Id"},
        {"MUSICBRAINZ_ARTISTID","MusicBrainz Artist Id"},
        {"MUSICBRAINZ_ALBUMARTISTID","MusicBrainz Album Artist Id"},
        {"MUSICBRAINZ_RELEASETRACKID","MusicBrainz Release Track Id"},
        {"MUSICBRAINZ_TRACKID","MUSICBRAINZ_TRACKID"},
        {"SYNCEDLYRICS","SYNCEDLYRICS"}, {"UNSYNCEDLYRICS","UNSYNCEDLYRICS"}
    };
    size_t i;
    for (i=0; i<sizeof(map)/sizeof(map[0]); ++i) {
        const char *v = flac_value(block, map[i].key);
        const char *id = map[i].frame;
        const char *desc = "";
        char number[80];
        if (!v) continue;
        if (strlen(id)>4) {
            desc = id;
            id = "TXXX";
        }
        if (!flame_tag_missing(gf, id)) continue;
        if ((!strcmp(id,"TRCK") || !strcmp(id,"TPOS")) && !strchr(v,'/')) {
            int track = !strcmp(id,"TRCK");
            const char *total = flac_value(block, track ? "TRACKTOTAL" : "DISCTOTAL");
            if (!total) total = flac_value(block, track ? "TOTALTRACKS" : "TOTALDISCS");
            if (total && strlen(v)+strlen(total)+2 <= sizeof(number)) {
                snprintf(number, sizeof(number), "%s/%s", v, total);
                v = number;
            }
        }
        if (flame_tag_text(gf, id, desc, v))
            fprintf(stderr, "Warning: cannot transfer FLAC %s\n", map[i].key);
    }
}

static void
flac_import(lame_t gf, const char *path)
{
    FLAC__Metadata_Chain *chain;
    FLAC__Metadata_Iterator *it;
    const FLAC__StreamMetadata_Picture *cover = NULL;
    const char *ext = strrchr(path, '.');
    if (!ext || strcasecmp(ext, ".flac") || !flame_tag_missing(gf, NULL)) return;
    chain = FLAC__metadata_chain_new();
    it = FLAC__metadata_iterator_new();
    if (!chain || !it || !FLAC__metadata_chain_read(chain, path)) {
        fprintf(stderr, "Warning: could not read FLAC tags\n");
        goto done;
    }
    FLAC__metadata_iterator_init(it, chain);
    do {
        const FLAC__StreamMetadata *b = FLAC__metadata_iterator_get_block(it);
        if (b->type == FLAC__METADATA_TYPE_VORBIS_COMMENT)
            flac_comments(gf, b);
        else if (b->type == FLAC__METADATA_TYPE_PICTURE) {
            const FLAC__StreamMetadata_Picture *p = &b->data.picture;
            if (p->data_length < 5 || !p->data ||
                (memcmp(p->data,"\xff\xd8",2) && memcmp(p->data,"\x89PNG",4)
                 && memcmp(p->data,"GIF8",4))) continue;
            if (!cover || (cover->type != FLAC__STREAM_METADATA_PICTURE_TYPE_FRONT_COVER &&
                           p->type == FLAC__STREAM_METADATA_PICTURE_TYPE_FRONT_COVER))
                cover = p;
        }
    } while (FLAC__metadata_iterator_next(it));
    if (cover && flame_tag_missing(gf,"APIC")) {
        id3tag_add_v2_4_UTF8(gf);
        if (id3tag_set_albumart(gf,(const char *)cover->data,cover->data_length))
            fprintf(stderr, "Warning: cannot transfer FLAC artwork\n");
    }
done:
    if (it) FLAC__metadata_iterator_delete(it);
    if (chain) FLAC__metadata_chain_delete(chain);
}
