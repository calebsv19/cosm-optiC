#include "procedural/procedural_solid_authored_material.h"
#include "procedural/procedural_solid_material_graph.h"

#include <json-c/json.h>
#include <fcntl.h>
#include <libgen.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

static void usage(const char *program) {
    fprintf(stderr,
        "usage:\n"
        "  %s catalog\n"
        "  %s init --template ID --graph-id ID --binding-id ID "
        "--binding-digest SHA --output PATH\n"
        "  %s set-controls --graph PATH --expected-digest SHA --values FILE [--snapshot PATH]\n"
        "  %s expose --graph PATH --expected-digest SHA --definition FILE [--snapshot PATH]\n"
        "  %s effective --graph PATH --reference FILE --output NEW_PATH\n"
        "  %s set-control --graph PATH --expected-digest SHA --control ID --value N [--snapshot PATH]\n"
        "  %s inspect --graph PATH\n"
        "  %s set --graph PATH --expected-digest SHA --node ID "
        "--parameter ID --value N [--snapshot PATH]\n"
        "  %s connect --graph PATH --expected-digest SHA --node ID "
        "--input a|b --source ID [--snapshot PATH]\n"
        "  %s add-node --graph PATH --expected-digest SHA --node ID "
        "--kind KIND [--input-a ID] [--input-b ID] [--region-kind NAME] [--snapshot PATH]\n"
        "  %s set-layer-weight --graph PATH --expected-digest SHA "
        "--material-id ID --source ID [--snapshot PATH]\n"
        "  %s bind-layer --graph PATH --expected-digest SHA "
        "--material-id ID --material PATH [--snapshot PATH]\n"
        "  %s compile --graph PATH\n"
        "  %s restore --graph PATH --snapshot PATH "
        "--expected-digest SHA\n", program, program, program, program, program, program, program,
        program, program, program, program, program, program, program);
}

static const char *arg_value(int argc, char **argv, const char *key) {
    for (int i = 2; i + 1 < argc; ++i)
        if (strcmp(argv[i], key) == 0) return argv[i + 1];
    return NULL;
}

static bool save_snapshot(
    const char *path, const ProceduralSolidMaterialGraphV1 *graph,
    ProceduralSolidMaterialGraphReport *report) {
    return !path ||
        ProceduralSolidMaterialGraphV1_SaveJsonFileAtomic(path, graph, report);
}

static int fail(const ProceduralSolidMaterialGraphReport *report) {
    fprintf(stderr, "{\"status\":\"error\",\"field\":\"%s\","
                    "\"message\":\"%s\"}\n",
            report ? report->field : "", report ? report->message : "error");
    return 1;
}

static void print_receipt(
    const char *operation, const ProceduralSolidMaterialGraphV1 *graph,
    const char *digest) {
    printf("{\"status\":\"ok\",\"operation\":\"%s\",\"graph_id\":\"%s\","
           "\"graph_digest_sha256\":\"%s\",\"node_count\":%zu,"
           "\"layer_count\":%zu}\n",
           operation, graph->graph_id, digest,
           graph->node_count, graph->layer_count);
}

static void emit_json(json_object *object) {
    puts(json_object_to_json_string_ext(object, JSON_C_TO_STRING_PLAIN));
    json_object_put(object);
}

static int run(int argc, char **argv) {
    ProceduralSolidMaterialGraphV1 graph, edited;
    ProceduralSolidMaterialGraphReport report = {0};
    char digest[PROCEDURAL_SOLID_MATERIAL_GRAPH_DIGEST_CAPACITY] = {0};
    const char *command;
    const char *path;
    if (argc < 2) {
        usage(argv[0]);
        return 2;
    }
    command = argv[1];
    if (strcmp(command, "catalog") == 0) {
        emit_json(ProceduralSolidMaterialNodeCatalog());
        return 0;
    }
    path = arg_value(argc, argv, "--graph");
    if (strcmp(command, "init") == 0) {
        const char *template_id = arg_value(argc, argv, "--template");
        const char *graph_id = arg_value(argc, argv, "--graph-id");
        const char *binding_id = arg_value(argc, argv, "--binding-id");
        const char *binding_digest = arg_value(argc, argv, "--binding-digest");
        const char *output = arg_value(argc, argv, "--output");
        if (!template_id || !graph_id || !binding_id || !binding_digest ||
            !output ||
            !ProceduralSolidMaterialGraphV1_FromTemplate(
                template_id, graph_id, binding_id, binding_digest,
                &graph, &report) ||
            !ProceduralSolidMaterialGraphV1_SaveJsonFileAtomic(
                output, &graph, &report) ||
            !ProceduralSolidMaterialGraphV1_Digest(
                &graph, digest, &report)) return fail(&report);
        print_receipt("init", &graph, digest);
        return 0;
    }
    if (!path ||
        !ProceduralSolidMaterialGraphV1_LoadJsonFile(
            path, &graph, &report) ||
        !ProceduralSolidMaterialGraphV1_Digest(
            &graph, digest, &report)) return fail(&report);
    if (strcmp(command, "effective") == 0) {
        const char *ref_path = arg_value(argc, argv, "--reference");
        const char *output = arg_value(argc, argv, "--output");
        json_object *ref = ref_path ? json_object_from_file(ref_path) : NULL;
        bool ok = json_object_is_type(ref, json_type_object) && output &&
            ProceduralSolidMaterialGraphV1_LoadEffective(path, ref, &edited, digest, &report);
        json_object_put(ref);
        if (!ok) return fail(&report);
        int fd = open(output, O_WRONLY | O_CREAT | O_EXCL, 0600);
        if (fd < 0) { perror("effective output"); return 1; }
        close(fd);
        if (!ProceduralSolidMaterialGraphV1_SaveJsonFileAtomic(output, &edited, &report)) {
            unlink(output);
            return fail(&report);
        }
        print_receipt(command, &edited, report.graph_digest_sha256);
        return 0;
    }
    if (strcmp(command, "inspect") == 0 ||
        strcmp(command, "compile") == 0) {
        print_receipt(command, &graph, digest);
        if (strcmp(command, "compile") == 0) return 0;
        for (size_t i = 0u; i < graph.node_count; ++i) {
            const ProceduralSolidMaterialNodeV1 *node = &graph.nodes[i];
            json_object *row = json_object_new_object();
            json_object_object_add(row, "node_id", json_object_new_string(node->node_id));
            json_object_object_add(row, "kind", json_object_new_string(ProceduralSolidMaterialNodeKind_Name(node->kind)));
            json_object_object_add(row, "input_a", json_object_new_string(node->input_a));
            json_object_object_add(row, "input_b", json_object_new_string(node->input_b));
            json_object_object_add(row, "value", json_object_new_double(node->value));
            json_object_object_add(row, "minimum", json_object_new_double(node->minimum));
            json_object_object_add(row, "maximum", json_object_new_double(node->maximum));
            json_object_object_add(row, "scale", json_object_new_double(node->scale));
            json_object_object_add(row, "offset", json_object_new_double(node->offset));
            json_object_object_add(row, "seed", json_object_new_int(node->seed));
            json_object_object_add(row, "region_kind", json_object_new_string(node->region_kind));
            emit_json(row);
        }
        if (graph.control_count) {
            json_object *document = ProceduralSolidMaterialGraphV1_ToJson(&graph);
            json_object *row = json_object_new_object();
            json_object_object_add(row, "controls", ProceduralSolidMaterialGraphV1_ControlReadback(document));
            emit_json(row);
            json_object_put(document);
        }
        for (size_t i = 0u; i < graph.layer_count; ++i) {
            const ProceduralSolidMaterialLayerV1 *layer = &graph.layers[i];
            json_object *row = json_object_new_object();
            json_object_object_add(row, "layer", json_object_new_int((int)i));
            json_object_object_add(row, "material_id", json_object_new_string(layer->material_id));
            json_object_object_add(row, "weight_node_id", json_object_new_string(layer->weight_node_id));
            json_object_object_add(row, "material_path", json_object_new_string(layer->material_path));
            emit_json(row);
        }
        return 0;
    }
    const char *expected = arg_value(argc, argv, "--expected-digest");
    const char *snapshot = arg_value(argc, argv, "--snapshot");
    if (!expected || strcmp(expected, digest) != 0) {
        fprintf(stderr, "{\"status\":\"error\",\"field\":\"expected_base_digest\","
                        "\"message\":\"material graph changed or expected digest missing\"}\n");
        return 1;
    }
    struct stat graph_info, snapshot_info;
    if (snapshot && stat(path, &graph_info) == 0 && stat(snapshot, &snapshot_info) == 0 &&
        graph_info.st_dev == snapshot_info.st_dev && graph_info.st_ino == snapshot_info.st_ino) {
        fprintf(stderr, "{\"status\":\"error\",\"field\":\"snapshot\","
                        "\"message\":\"snapshot must be a separate file\"}\n");
        return 1;
    }
    if (strcmp(command, "restore") == 0) {
        if (!snapshot ||
            !ProceduralSolidMaterialGraphV1_LoadJsonFile(
                snapshot, &edited, &report) ||
            !ProceduralSolidMaterialGraphV1_SaveJsonFileAtomic(
                path, &edited, &report) ||
            !ProceduralSolidMaterialGraphV1_Digest(
                &edited, digest, &report)) return fail(&report);
        print_receipt("restore", &edited, digest);
        return 0;
    }
    {
        if (strcmp(command, "set-controls") == 0) {
            const char *file = arg_value(argc, argv, "--values");
            json_object *values = file ? json_object_from_file(file) : NULL;
            bool ok = ProceduralSolidMaterialGraphV1_SetControls(&graph, expected, values, &edited, &report);
            json_object_put(values);
            if (!ok) return fail(&report);
        } else if (strcmp(command, "expose") == 0) {
            const char *file = arg_value(argc, argv, "--definition");
            json_object *control = file ? json_object_from_file(file) : NULL;
            bool ok = ProceduralSolidMaterialGraphV1_PublishControl(&graph, expected, control, &edited, &report);
            json_object_put(control);
            if (!ok) return fail(&report);
        } else if (strcmp(command, "set-control") == 0) {
            if (!ProceduralSolidMaterialGraphV1_SetControl(&graph, expected,
                    arg_value(argc, argv, "--control"), arg_value(argc, argv, "--value"),
                    &edited, &report)) return fail(&report);
        } else if (strcmp(command, "set") == 0) {
            if (!ProceduralSolidMaterialGraphV1_SetParameter(
                    &graph, expected, arg_value(argc, argv, "--node"),
                    arg_value(argc, argv, "--parameter"),
                    arg_value(argc, argv, "--value"), &edited, &report))
                return fail(&report);
        } else if (strcmp(command, "connect") == 0) {
            if (!ProceduralSolidMaterialGraphV1_Connect(
                    &graph, expected, arg_value(argc, argv, "--node"),
                    arg_value(argc, argv, "--input"),
                    arg_value(argc, argv, "--source"), &edited, &report))
                return fail(&report);
        } else if (strcmp(command, "add-node") == 0) {
            ProceduralSolidMaterialNodeKind kind;
            if (!ProceduralSolidMaterialNodeKind_FromName(arg_value(argc, argv, "--kind"), &kind)) {
                fprintf(stderr, "{\"status\":\"error\",\"field\":\"kind\","
                                "\"message\":\"unknown node kind\"}\n");
                return 1;
            }
            if (!ProceduralSolidMaterialGraphV1_AddNode(
                    &graph, expected, arg_value(argc, argv, "--node"), kind,
                    arg_value(argc, argv, "--input-a"), arg_value(argc, argv, "--input-b"),
                    arg_value(argc, argv, "--region-kind"), &edited, &report))
                return fail(&report);
        } else if (strcmp(command, "set-layer-weight") == 0) {
            if (!ProceduralSolidMaterialGraphV1_SetLayerWeight(
                    &graph, expected, arg_value(argc, argv, "--material-id"),
                    arg_value(argc, argv, "--source"), &edited, &report))
                return fail(&report);
        } else if (strcmp(command, "bind-layer") == 0) {
            const char *material_id =
                arg_value(argc, argv, "--material-id");
            const char *material_path =
                arg_value(argc, argv, "--material");
            ProceduralSolidAuthoredMaterialV1 material;
            ProceduralSolidAuthoredMaterialReport material_report;
            char material_digest[
                PROCEDURAL_SOLID_AUTHORED_MATERIAL_DIGEST_CAPACITY] = {0};
            bool found = false;
            if (!material_id ||
                !material_path ||
                !ProceduralSolidAuthoredMaterialV1_LoadJsonFile(
                    material_path, &material, &material_report) ||
                strcmp(material.material_id, material_id) != 0 ||
                !ProceduralSolidAuthoredMaterialV1_Digest(
                    &material, material_digest, &material_report))
                return fail(&report);
            edited = graph;
            for (size_t i = 0u; i < edited.layer_count; ++i) {
                if (strcmp(edited.layers[i].material_id, material_id) == 0) {
                    snprintf(edited.layers[i].material_path,
                             sizeof(edited.layers[i].material_path), "%s",
                             material_path);
                    snprintf(edited.layers[i].material_digest_sha256,
                             sizeof(edited.layers[i].material_digest_sha256),
                             "%s", material_digest);
                    found = true;
                }
            }
            if (!found ||
                !ProceduralSolidMaterialGraphV1_Validate(&edited, &report))
                return fail(&report);
        } else {
            usage(argv[0]);
            return 2;
        }
        if (!ProceduralSolidMaterialGraphV1_Digest(&edited, digest, &report) ||
            !save_snapshot(snapshot, &graph, &report) ||
            !ProceduralSolidMaterialGraphV1_SaveJsonFileAtomic(path, &edited, &report))
            return fail(&report);
        print_receipt(command, &edited, digest);
    }
    return 0;
}


int main(int argc, char **argv) {
    if (argc < 2 || strcmp(argv[1], "catalog") == 0 || strcmp(argv[1], "inspect") == 0 ||
        strcmp(argv[1], "effective") == 0 || strcmp(argv[1], "compile") == 0) return run(argc, argv);
    const char *path = arg_value(argc, argv, strcmp(argv[1], "init") == 0 ? "--output" : "--graph");
    if (!path) return run(argc, argv);

    /* Atomic rename replaces the file inode. The directory remains stable
       from the guarded load through publication by cooperating CLI writers. */
    char *copy = strdup(path);
    if (!copy) return 1;
    int fd = open(dirname(copy), O_RDONLY | O_DIRECTORY);
    free(copy);
    if (fd < 0 || flock(fd, LOCK_EX) != 0) {
        if (fd >= 0) close(fd);
        fprintf(stderr, "{\"status\":\"error\",\"field\":\"graph\","
                        "\"message\":\"cannot lock graph directory\"}\n");
        return 1;
    }
    int result = run(argc, argv);
    close(fd);
    return result;
}
