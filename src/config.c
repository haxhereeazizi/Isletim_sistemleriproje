#include "config.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LINE_LEN 256
#define MIN_THREADS 3          // Odev geregi en az 3 is parcacigi
#define MAX_CAPACITY 1000000
#define MAX_DURATION 86400
#define MAX_INTERVAL 600000

// Satirdan yorumu ve tum bosluk karakterlerini temizler
static void clean_line(char *line)
{
    char *comment = strstr(line, "//");
    if (comment != NULL)
        *comment = '\0';
    comment = strchr(line, '#');
    if (comment != NULL)
        *comment = '\0';

    char *write = line;
    for (char *read = line; *read != '\0'; read++)
        if (!isspace((unsigned char)*read))
            *write++ = *read;
    *write = '\0';
}

// Kimlik kontrolu: harfle baslar; harf, rakam veya '_' icerir
static int valid_name(const char *name)
{
    size_t length = strlen(name);
    if (length == 0 || length >= NAME_LEN || !isalpha((unsigned char)name[0]))
        return 0;
    for (size_t i = 1; i < length; i++)
        if (!isalnum((unsigned char)name[i]) && name[i] != '_')
            return 0;
    return 1;
}

// Metnin tamami [1, max] araliginda bir tamsayi ise degerini, degilse -1 doner
static int parse_positive(const char *text, int max)
{
    char *end;
    if (!isdigit((unsigned char)text[0]))
        return -1;
    long value = strtol(text, &end, 10);
    return (*end == '\0' && value > 0 && value <= max) ? (int)value : -1;
}

static int find_buffer(const Config *c, const char *name)
{
    for (int i = 0; i < c->buffer_count; i++)
        if (strcmp(c->buffers[i].name, name) == 0)
            return i;
    return -1;
}

static ThreadSpec *find_thread(Config *c, const char *id)
{
    for (int i = 0; i < c->thread_count; i++)
        if (strcmp(c->threads[i].id, id) == 0)
            return &c->threads[i];
    return NULL;
}

// "A[22]" satirini isler. Hata varsa aciklamasini dondurur
static const char *parse_buffer(Config *c, char *line)
{
    char *open = strchr(line, '[');
    char *close = strchr(line, ']');
    if (close == NULL || close < open || close[1] != '\0')
        return "tampon tanimi AD[boyut] biciminde olmali";
    *open = '\0';
    *close = '\0';

    int capacity = parse_positive(open + 1, MAX_CAPACITY);
    if (!valid_name(line))
        return "gecersiz tampon adi";
    if (capacity < 0)
        return "gecersiz tampon boyutu";
    if (find_buffer(c, line) >= 0)
        return "ayni tampon iki kez tanimlanmis";
    if (c->buffer_count == MAX_RESOURCES)
        return "cok fazla tampon";

    BufferSpec *b = &c->buffers[c->buffer_count++];
    snprintf(b->name, NAME_LEN, "%s", line);
    b->capacity = capacity;
    return NULL;
}

// "P1>A", "A>C1" ve "B>C3>A" satirlarini isler
static const char *parse_connection(Config *c, char *line)
{
    char *first = line;
    char *second = strchr(line, '>');
    *second++ = '\0';
    char *third = strchr(second, '>');
    if (third != NULL)
        *third++ = '\0';

    const char *id;
    int input = -1, output = -1;

    if (find_buffer(c, first) >= 0)
    {
        // Sol taraf tampon: tuketici (istege bagli olarak ureten)
        input = find_buffer(c, first);
        id = second;
        if (third != NULL && (output = find_buffer(c, third)) < 0)
            return "cikis tamponu tanimli degil";
    }
    else
    {
        // Sol taraf tampon degil: uretici
        id = first;
        if (third != NULL || (output = find_buffer(c, second)) < 0)
            return "uretici satiri KIMLIK>TAMPON biciminde ve tampon tanimli olmali";
    }

    if (!valid_name(id) || find_buffer(c, id) >= 0)
        return "gecersiz is parcacigi kimligi";
    if (find_thread(c, id) != NULL)
        return "ayni is parcacigi iki kez tanimlanmis";
    if (c->thread_count == MAX_THREADS)
        return "cok fazla is parcacigi";

    ThreadSpec *t = &c->threads[c->thread_count++];
    snprintf(t->id, NAME_LEN, "%s", id);
    t->input = input;
    t->output = output;
    t->interval_ms = -1;
    t->lock_first = -1;
    t->lock_second = -1;
    return NULL;
}

// "t:20" (sure) ve "P1:2" (aralik) satirlarini isler
static const char *parse_timing(Config *c, char *line)
{
    char *value = strchr(line, ':');
    *value++ = '\0';

    if (strcmp(line, "t") == 0)
    {
        if (c->duration_seconds > 0)
            return "calisma suresi iki kez tanimlanmis";
        c->duration_seconds = parse_positive(value, MAX_DURATION);
        return c->duration_seconds < 0 ? "gecersiz calisma suresi" : NULL;
    }

    ThreadSpec *t = find_thread(c, line);
    if (t == NULL)
        return "zamanlama verilen is parcacigi tanimli degil";
    if (t->interval_ms > 0)
        return "zamanlama iki kez tanimlanmis";
    t->interval_ms = parse_positive(value, MAX_INTERVAL);
    return t->interval_ms < 0 ? "gecersiz zamanlama degeri" : NULL;
}

// "P1!A,B" satirini (yapay kilit sirasi) isler
static const char *parse_injection(Config *c, char *line)
{
    char *first = strchr(line, '!');
    *first++ = '\0';
    char *second = strchr(first, ',');
    if (second == NULL)
        return "kilit sirasi KIMLIK!TAMPON,TAMPON biciminde olmali";
    *second++ = '\0';

    ThreadSpec *t = find_thread(c, line);
    if (t == NULL)
        return "kilit sirasi verilen is parcacigi tanimli degil";
    t->lock_first = find_buffer(c, first);
    t->lock_second = find_buffer(c, second);
    if (t->lock_first < 0 || t->lock_second < 0 ||
        t->lock_first == t->lock_second)
        return "kilit sirasi iki farkli ve tanimli tampon icermeli";
    return NULL;
}

// Dosya uc gecisle okunur: once tamponlar, sonra baglantilar, en son
// zamanlamalar. Boylece satirlarin dosyadaki sirasi onemli olmaz.
int config_load(const char *path, Config *config)
{
    memset(config, 0, sizeof(*config));

    FILE *file = fopen(path, "r");
    if (file == NULL)
    {
        perror(path);
        return -1;
    }

    const char *error = NULL;
    int number = 0;

    for (int pass = 0; pass < 3 && error == NULL; pass++)
    {
        char line[LINE_LEN];
        rewind(file);
        number = 0;

        while (error == NULL && fgets(line, sizeof(line), file) != NULL)
        {
            number++;
            if (strchr(line, '\n') == NULL && !feof(file))
            {
                error = "satir cok uzun";
                break;
            }
            clean_line(line);

            // Bazi editorlerin dosya basina ekledigi UTF-8 BOM atlanir
            char *text = line;
            if (number == 1 && strncmp(text, "\xEF\xBB\xBF", 3) == 0)
                text += 3;
            if (*text == '\0')
                continue;

            int kind; // 0: tampon, 1: baglanti, 2: zamanlama/kilit sirasi
            if (strchr(text, '['))
                kind = 0;
            else if (strchr(text, '>'))
                kind = 1;
            else if (strchr(text, ':') || strchr(text, '!'))
                kind = 2;
            else
            {
                error = "taninmayan satir";
                break;
            }
            if (kind != pass)
                continue;

            if (kind == 0)
                error = parse_buffer(config, text);
            else if (kind == 1)
                error = parse_connection(config, text);
            else if (strchr(text, '!'))
                error = parse_injection(config, text);
            else
                error = parse_timing(config, text);
        }
    }

    if (error == NULL && ferror(file))
        error = "dosya okunamadi";
    fclose(file);

    if (error != NULL)
    {
        fprintf(stderr, "%s:%d: hata: %s\n", path, number, error);
        return -1;
    }

    // Dosyanin butununu ilgilendiren kontroller
    if (config->buffer_count == 0)
        error = "hic tampon tanimlanmamis";
    else if (config->duration_seconds <= 0)
        error = "calisma suresi (t:saniye) tanimlanmamis";
    else if (config->thread_count < MIN_THREADS)
        error = "en az 3 is parcacigi gerekli";
    if (error != NULL)
    {
        fprintf(stderr, "%s: hata: %s\n", path, error);
        return -1;
    }

    for (int i = 0; i < config->thread_count; i++)
        if (config->threads[i].interval_ms < 0)
        {
            fprintf(stderr, "%s: hata: %s icin zamanlama tanimlanmamis\n",
                    path, config->threads[i].id);
            return -1;
        }

    return 0;
}
