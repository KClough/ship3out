/* Included by the Lab game machine, alongside its race witness. */
typedef struct {
    const char *path;
    FILE *file;
    unsigned word;
    ShipInputAudit input;
} LabTelemetry;

static bool lab_telemetry_open(LabTelemetry *trace)
{
    trace->path = getenv("SHIP3OUT_LAB_TRACE");
    if (!trace->path) return true;
    trace->file = fopen(trace->path, "wx");
    if (!trace->file) {
        perror(trace->path);
        return false;
    }
    fputs("word,ticks,field,sample,physics,witness,x,y,z,vx,vy,vz,speed,contact,shield,latch,polls,pad1,pad2,brakes\n", trace->file);
    return true;
}

static void lab_telemetry_begin(LabTelemetry *trace)
{
    if (!trace->file) return;
    trace->input = (ShipInputAudit){0};
    game_host.input_audit = &trace->input;
}

static bool lab_telemetry_sample(LabTelemetry *trace, const LinkFrame *frame, const ShipPsyzClock *clock)
{
    const unsigned i = race_primary_racer_index;
    if (i >= race_racer_count || i >= 15) return false;
    const Ship *s = &race_ships[i];
    const ShipInputAudit *input = &trace->input;
    int written = fprintf(trace->file, "%u,%" PRIu64 ",%u,%u,%u,%08x,%d,%d,%d,%d,%d,%d,%d,%u,%d,%u,%d,%" PRIu64 ",%" PRIu64 ",%u\n",
                          ++trace->word, clock->ticks, frame->frame, frame->race_tick, frame->physics_steps, race_witness(),
                          s->pos.vx, s->pos.vy, s->pos.vz, s->vel.vx, s->vel.vy, s->vel.vz, s->speed,
                          game.race.contact_pushed[i], 100*256 - game.race.energy_fraction[i],
                          input->latch, input->polls, input->pad[0], input->pad[1], input->brakes);
    game.race.contact_pushed[i] = 0;
    if (written < 0) perror(trace->path);
    return written >= 0;
}

static bool lab_telemetry_close(LabTelemetry *trace)
{
    game_host.input_audit = NULL;
    if (!trace->file || !fclose(trace->file)) return true;
    perror(trace->path);
    return false;
}
