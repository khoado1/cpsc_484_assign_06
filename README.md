# cpsc_484_assign_06

• Your name and the names of any students with whom you collaborated, including a description of the collaboration.: Khoa Do 

• References, books, websites, or other resources that were useful during the assignment.:
Video reference from the professor.

• The measured render times for the BVH and brute-force configurations, the triangle count of your scene, and your expected performance ratio. 
BVH: 8.64 s, 4866 triangles

Brute Force: 409.41s, 4866 triangles

Ratio: 8.64/409.41 = .021

• An explanation of why transmittance() cannot be implemented in terms of occluded().:
occluded() returns only whether any blocking intersection exists and stops at the first hit
transmittance() goes through the transparent surface.

• An explanation of surface acne, including what you observed before correcting it. If you did not observe it, describe the implementation choice that prevented it.:
Surface acne occurs when a secondary ray causes dark spots or speckles.

• An explanation of why the recursion-depth check must occur before casting the first reflection ray, and what visual result would occur if the check were performed afterward.
The recursion-depth check must occur before the casting so that we don't get an extra ray.

• Known problems in your implementation and your assessment of their causes. Be specific; this information will be considered when evaluating partial credit.: There are some surface acne that I have not yet resolved.

• Any additional comments about the assignment, including requirements that were unclear or portions that were particularly challenging or useful.: n/a
