# Product scope

**One purpose:** make the work of a Computer Vision developer easier, and do it in one standard way, from the camera to the
product that acts on what was seen. A program and a library, on GStreamer and NVIDIA DeepStream.

A change names what it does for that person in one sentence. If the sentence is only about the program itself, leave it out.

## The jobs, in the order that person meets them

1. **Draw** the way of the picture: cameras, model, tracker, screen, file, network; by hand, from a command or with an AI.
2. **Know early** what does not fit: a link, a file, a setting that contradicts another, a limit the product will meet later.
3. **See** it work: the picture, what was found, which element holds the others up.
4. **Step in** where no element does the job: an element of one's own, in a script, C++ or CUDA.
5. **Drive** it from the product: a class in Python or C++ that hears what was seen and changes the pipeline while it plays.

## Three questions for every idea

1. Do GStreamer or DeepStream already have it? Use theirs: properties, action signals, bus messages, probes, `appsink`,
   base classes. Never build a second one beside it.
2. Is it drawing, connecting or checking early? If not, it is not our work.
3. Does it make a real vision project easier? If not, do not stand in its way, and spend no work on it.

## How it treats the person

- **A value is theirs.** A threshold, a size or an interval is never refused or called wrong. A note may say what follows from
  it. Only what cannot play is an error.
- **Nothing is closed.** Below every name of ours is the GStreamer element itself, and it can be reached.

## What does not come in

- An end-user application for one trade, such as a surveillance wall: that is what people build with this.
- Training a model, labelling pictures, editing video on a timeline.
- A cloud, an account or tracking. Everything works on the user's computer, without a network.
