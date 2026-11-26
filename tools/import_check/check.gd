extends SceneTree

func _initialize():
    var paths = OS.get_cmdline_user_args()
    if paths.is_empty():
        quit(2)
        return
    for path in paths:
        var document = GLTFDocument.new()
        var state = GLTFState.new()
        if document.append_from_file(path, state) != OK:
            push_error("Cannot parse " + path)
            quit(1)
            return
        var node = document.generate_scene(state)
        if not node or node.find_children("*", "MeshInstance3D", true, false).is_empty():
            push_error("Missing render geometry in " + path)
            quit(1)
            return
        if path.ends_with("/warden.glb"):
            var players = node.find_children("*", "AnimationPlayer", true, false)
            if players.is_empty() or players[0].get_animation_list().size() < 2:
                push_error("Missing warden clips")
                quit(1)
                return
            for clip in players[0].get_animation_list():
                players[0].play(clip)
                players[0].advance(0.25)
        print("Imported ", path.get_file())
        node.free()
    quit()
