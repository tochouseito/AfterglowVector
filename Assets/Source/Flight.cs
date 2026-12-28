using Cue;

[Script("av.Flight", "Afterglow Vector", 1)]
[NativeBase("Native/Director.h", "av::Director")]
public sealed class FlightDirector : Behaviour
{
    [NativeCall("step")] private extern void Step();

    protected override void Update()
    {
        Step();
    }
}
